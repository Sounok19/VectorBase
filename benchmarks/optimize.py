"""Local one-factor sweeps with a separate question set for confirmation."""
import argparse
import json
from pathlib import Path
import platform
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import ask

VARIANTS = {
    "baseline": (3, "original", ask.MODEL),
    "one": (1, "original", ask.MODEL),
    "five": (5, "original", ask.MODEL),
    "focused": (3, "focused", ask.MODEL),
    "large": (3, "original", ask.LARGE),
}

def dump(path, data):
    path.write_text(json.dumps(data, indent=2),encoding="utf8")

def read(path):
    return json.loads(path.read_text(encoding="utf8"))

def initialize(out):
    out.mkdir(parents=True,exist_ok=False)
    source = ROOT/"results"/"lesson-10"
    base = read(source/"fixture.json")
    hold = read(Path(__file__).with_name("holdout.json"))
    if set(q for q,_,_ in hold) & set(q for q,_,_ in base["cases"]):
        raise ValueError("Questions must be disjoint")
    shutil.copyfile(source/"campus.sqlite",out/"campus.sqlite")
    dump(out/"plan.json",dict(documents=base["documents"],tune=base["cases"],holdout=hold,
         variants=VARIANTS, prompts=ask.PROMPTS, python=platform.python_version(),
         ollama=ask.api("version"),cpu=platform.processor(), retrieval="hybrid",
         selection="Among non-baseline variants maximize withheld, then strict answerable passes, then minimize median seconds."))

def execute(out, stage, names):
    plan = read(out/"plan.json")
    if plan["prompts"]!=ask.PROMPTS or plan["variants"]!={n:list(v) for n,v in VARIANTS.items()}:
        raise ValueError("Run configuration changed")
    cases = plan[stage]
    db = out/"campus.sqlite"
    log = out/(stage+".jsonl")
    prior = [json.loads(x) for x in log.read_text().splitlines()] if log.exists() else []
    done = {(r["variant"],r["case"]) for r in prior}
    todo = [n for n in names if any((n,i) not in done for i in range(1,len(cases)+1))]
    if not todo:
        return
    tags = {m["name"]:m["digest"] for m in ask.api("tags")["models"]}
    meta = out/"models.json"
    models = read(meta) if meta.exists() else {}
    for model in {ask.embeddings.MODEL, *(VARIANTS[n][2] for n in todo)}:
        if model not in tags:
            raise RuntimeError(f"Run ollama pull {model} and resume")
        if models.setdefault(model,tags[model])!=tags[model]:
            raise ValueError("Model changed during experiment")
    dump(meta,models)
    for name in todo:
        k,prompt,model = VARIANTS[name]
        ask.pipeline(db,"What comes with a camera?",k,model=model,prompt=prompt)
    with log.open("a",encoding="utf8") as f:
        for i,(q,_,_) in enumerate(cases,1):
            offset=(i-1)%len(names)
            for name in names[offset:]+names[:offset]:
                if (name,i) in done:
                    continue
                k,prompt,model = VARIANTS[name]
                row = dict(case=i,question=q,mode="hybrid",variant=name,k=k,model=model,prompt=prompt)
                ask.pipeline(db,q,k,trace=row,model=model,prompt=prompt)
                print(json.dumps(row),file=f,flush=True)
                print(stage,i,name,round(row["total_s"],2),flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out",type=Path)
    parser.add_argument("--phase",choices=["small","large","confirm","all"],default="all")
    parser.add_argument("--resume",action="store_true")
    args=parser.parse_args()
    out=args.out
    if not args.resume:
        initialize(out)
    if args.phase in ("small","all"):
        execute(out,"tune",list(VARIANTS)[:-1])
    if args.phase in ("large","all"):
        execute(out,"tune",["large"])
    if args.phase in ("confirm","all"):
        from optimize_report import select, report
        winner=select(out)
        execute(out,"holdout",["baseline",winner])
        report(out)

if __name__=="__main__":
    main()
