"""Recompute the report offline from the recorded responses and reference data."""
import csv
import json
import math
from pathlib import Path
import re
import statistics
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from ask import UNKNOWN, INVALID

MODES = ("semantic","hybrid")

def matches(text, expected):
    # Require complete tokens, so 14 days cannot pass a check for 4 days.
    words = re.findall(r"\w+", expected.casefold())
    if words[-1] in ("thursdays","tuesdays"):
        words[-1] = words[-1][:-1]+"s?"
    return bool(re.search(r"\b"+r"\W+".join(words)+r"\b", text.casefold()))

def score(record, data):
    i = record["case"]
    q, label, expected = data["cases"][i-1]
    docs = {key+".txt":value for key,value in data["documents"].items()}
    hits = record["retrieved"]
    times = [record[k] for k in ("retrieval_s","generation_s","total_s")]
    if (record["question"] != q or len(hits)!=data["k"] or len(set(hits))!=len(hits)
        or not set(hits)<=docs.keys() or not set(record["supplied"])<=set(hits)
        or not all(math.isfinite(t) and t>=0 for t in times)
        or not math.isclose(sum(times[:2]),times[2])):
        raise ValueError(f"Invalid trace for case {i}")
    result = record["result"]
    status = {UNKNOWN:"abstained", INVALID:"blocked"}.get(result,"published")
    answer, _, evidence = result.partition("\n\nSources\n")
    citations = re.findall(r'^\[(\d+)\] (\w+\.txt) \| lines 1-1 \| passage (\d+)\n    "(.*)"$', evidence, re.M)
    if status=="published":
        if not citations or set(re.findall(r"\[(\d+)\]",answer))!={x[0] for x in citations}:
            raise ValueError(f"Broken citation markers in case {i}")
        for _, name, pid, quote in citations:
            if (name not in record["supplied"] or not quote or quote not in docs[name]
                    or int(pid)!=sorted(docs).index(name)+1):
                raise ValueError(f"Broken citation provenance in case {i}")
    gold = label+".txt" if label else None
    rank = hits.index(gold)+1 if gold in hits else None
    correct = status=="published" and matches(answer,expected) if gold else None
    relevant = sum(name==gold and matches(quote,expected) for _,name,_,quote in citations)
    cited = (bool(citations) and relevant==len(citations)) if gold else None
    ok = correct and cited if gold else status!="published"
    return dict(case=i,mode=record["mode"],question=q,expected=expected,gold=gold,
                top3=" ".join(hits),rank=rank,status=status,answer_match=correct,
                citations=len(citations),relevant_citations=relevant,evidence_match=cited,passed=ok,retrieval_s=times[0],generation_s=times[1],
                total_s=times[2],result=result)

def summarize(rows):
    yes = [r for r in rows if r["gold"]]
    no = [r for r in rows if not r["gold"]]
    published = [r for r in yes if r["status"]=="published"]
    total = sorted(r["total_s"] for r in rows)
    return dict(mode=rows[0]["mode"], answerable=len(yes), unsupported=len(no),
        top1=sum(r["rank"]==1 for r in yes), top3=sum(bool(r["rank"]) for r in yes),
        published=len(published), answer_matches=sum(r["answer_match"] for r in yes),
        citations=sum(r["citations"] for r in rows),
        relevant_citations=sum(r["relevant_citations"] for r in rows),
        evidence_matches=sum(r["evidence_match"] for r in published),
        grounded=sum(r["passed"] for r in yes), withheld=sum(r["passed"] for r in no),
        abstained=sum(r["status"]=="abstained" for r in no),
        blocked=sum(r["status"]=="blocked" for r in no),
        passed=sum(r["passed"] for r in rows), n=len(rows),
        median_retrieval_s=statistics.median(r["retrieval_s"] for r in rows),
        median_generation_s=statistics.median(r["generation_s"] for r in rows),
        median_s=statistics.median(total),p95_s=total[math.ceil(.95*len(total))-1])

def report(root):
    data=json.loads((root/"fixture.json").read_text(encoding="utf8"))
    records=[json.loads(s) for s in (root/"runs.jsonl").read_text(encoding="utf8").splitlines()]
    pairs={(r["case"],r["mode"]) for r in records}
    if len(records)!=len(pairs) or pairs!={(i,m) for i in range(1,len(data["cases"])+1) for m in MODES}:
        raise ValueError("Incomplete or duplicate paired trials")
    rows=[score(r,data) for r in records]
    summary=[summarize([r for r in rows if r["mode"]==m]) for m in MODES]
    for name,items in [("scores",rows),("summary",summary)]:
        with (root/(name+".csv")).open("w",encoding="utf8",newline="") as f:
            writer=csv.DictWriter(f,fieldnames=list(items[0]))
            writer.writeheader()
            writer.writerows(items)
    for s in summary:
        print(s)
    template=Path(__file__).with_name("rag_template.html").read_text(encoding="utf8")
    payload=json.dumps(dict(rows=rows,summary=summary,docs=data["documents"])).replace("<",r"\u003c")
    (root/"index.html").write_text(template.replace("__DATA__",payload),encoding="utf8")

if __name__=="__main__":
    report(Path(sys.argv[1]))
