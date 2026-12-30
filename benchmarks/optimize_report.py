"""Regrade Lesson 11 results offline without invoking a model."""
import csv
import json
from pathlib import Path
import sys
from optimize import read, dump
from rag_report import score, summarize

def grade(out,stage,names):
    plan=read(out/"plan.json")
    variants=plan["variants"]
    records=[json.loads(line) for line in (out/(stage+".jsonl")).read_text(encoding="utf8").splitlines()]
    keys={(r["variant"],r["case"]) for r in records}
    expected={(n,i) for n in names for i in range(1,len(plan[stage])+1)}
    if len(keys)!=len(records) or keys!=expected:
        raise ValueError("Incomplete, duplicate or unexpected trials for "+stage)
    graded=[]
    contexts={}
    for r in records:
        name=r["variant"]
        k,prompt,model=variants[name]
        if ([r["k"],r["prompt"],r["model"]]!=variants[name] or r["mode"]!=plan["retrieval"]
                or r["supplied"]!=r["retrieved"]):
            raise ValueError("Unexpected configuration or truncated prompt")
        key=(r["case"],k)
        if contexts.setdefault(key,r["supplied"])!=r["supplied"]:
            raise ValueError("Retrieval differed between runs with the same k")
        row=score(r,dict(cases=plan[stage],documents=plan["documents"],k=k))
        row["retrieved"]=row.pop("top3")
        row.update(stage=stage,variant=name,k=k,prompt=prompt,model=model)
        graded.append(row)
    summaries=[]
    for name in names:
        k,prompt,model=variants[name]
        group=[r for r in graded if r["variant"]==name]
        s=summarize(group)
        s["hit_at_k"]=s.pop("top3")
        s.update(stage=stage,variant=name,k=k,prompt=prompt,model=model,
            false_refusals=s["answerable"]-s["published"],
            wrong_publications=s["published"]-s["answer_matches"],
            unsupported_published=s["unsupported"]-s["withheld"])
        summaries.append(s)
    return summaries,graded

def challenger(summaries):
    candidates=[s for s in summaries if s["variant"]!="baseline"]
    return max(candidates,key=lambda s:(s["withheld"],s["grounded"],-s["median_s"]))["variant"]

def select(out):
    plan=read(out/"plan.json")
    summaries,_=grade(out,"tune",list(plan["variants"]))
    winner=challenger(summaries)
    locked=out/"selected.json"
    if locked.exists():
        if read(locked)["variant"]!=winner:
            raise ValueError("Selection no longer agrees with the tuning log")
    else:
        if (out/"holdout.jsonl").exists():
            raise ValueError("Missing pre-holdout selection")
        dump(locked,dict(variant=winner,rule=plan["selection"]))
    print("Challenger:",winner,flush=True)
    return winner

def report(out):
    plan=read(out/"plan.json")
    winner=select(out)
    summaries,rows=grade(out,"tune",list(plan["variants"]))
    confirmation,extra=grade(out,"holdout",["baseline",winner])
    rows+=extra
    summaries+=confirmation
    for name,items in [("scores",rows),("summary",summaries)]:
        with (out/(name+".csv")).open("w",encoding="utf8",newline="") as f:
            w=csv.DictWriter(f,fieldnames=list(items[0]))
            w.writeheader()
            w.writerows(items)
    view=dict(summary=summaries,rows=rows,winner=winner,docs=plan["documents"])
    template=Path(__file__).with_name("optimize_template.html").read_text(encoding="utf8")
    (out/"index.html").write_text(template.replace("__DATA__",json.dumps(view).replace("<",r"\u003c")),encoding="utf8")
    for s in summaries:
        print(s["stage"],s["variant"],s["passed"],"/",s["n"],round(s["median_s"],2))

if __name__=="__main__":
    report(Path(sys.argv[1]))
