"""Audit VectorBase CSVs and create a standalone, local HTML report. Python 3.9+."""
import csv
import json
import math
import sys
from collections import defaultdict
from pathlib import Path

root = Path(sys.argv[1])
methods = ["Scan", "KD-tree", "HNSW-5", "HNSW-15", "HNSW-50"]

def rows(name):
    with (root / (name + ".csv")).open(newline="") as f:
        for row in csv.DictReader(f):
            yield (int(row["n"]), int(row["d"]), row["metric"]), row

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def check(row, key, expected):
    require(abs(float(row[key]) - expected) <= 0.000501, (key, row, expected))

def pct(samples, p):
    return sorted(samples)[math.ceil(len(samples)*p/100) - 1]

def ratio(row, base, measured):
    if base == 0 or measured == 0:
        require(row["speedup"] == "N/A", "undefined speedup")
    else:
        check(row, "speedup", base/measured)

builds = dict(rows("build"))
summary = {(s,r["method"]):r for s,r in rows("summary")}
queries = {(s,int(r["query"]),r["method"]):r for s,r in rows("queries")}
timings = defaultdict(dict)
for s, r in rows("trials"):
    q, m, t = int(r["query"]), r["method"], int(r["trial"])
    key = s,q,m
    require(t not in timings[key] and 1 <= t <= 11, "duplicate or invalid trial")
    require(int(r["position"]) == (methods.index(m)-t-q+2)%5+1, "order")
    require(r["ids"] == queries[key]["ids"], "unstable trial")
    require(r["matched"] == queries[key]["matched"], "trial recall")
    require(0 <= float(r["us"]) < math.inf, "invalid duration")
    timings[key][t] = float(r["us"])

real = (root/"embedding.json").is_file()
cases = 1 if real else 8
require(len(builds)==cases and len(summary)==cases*5 and len(queries)==len(timings)==cases*100, "incomplete suite")
report = []
for s,b in builds.items():
    grid = []
    for m in methods:
        samples, count, ids = [], 0, []
        for q in range(1,21):
            ref = queries[s,q,"Scan"]["ids"].split()
            row = queries[s,q,m]
            got = row["ids"].split()
            require(len(set(got))==len(got)==5 and all(1<=int(i)<=s[0] for i in got), "bad IDs")
            require(m!="KD-tree" or got==ref, "exact search disagreement")
            matches = len(set(ref)&set(got))
            check(row,"matched",matches)
            count += matches
            times = list(timings[s,q,m].values())
            require(len(times)==11, "missing trial")
            samples.extend(times)
            med = pct(times,50)
            check(row,"median_us",med)
            ratio(row,pct(timings[s,q,"Scan"].values(),50),med)
            ids.append([list(map(int,got)),med])
        row = summary[s,m]
        p50,p95 = pct(samples,50),pct(samples,95)
        for k,v in [('p50_us',p50),('p95_us',p95),('matched',count),('total',100),('recall_pct',count)]:
            check(row,k,v)
        ratio(row,float(summary[s,"Scan"]["p50_us"]),p50)
        grid.append(dict(name=m,med=p50,tail=p95,recall=count,ids=ids))
    report.append(dict(n=s[0],d=s[1],metric=s[2],shared=float(b["shared_and_kd_ms"]),graph=float(b["hnsw_ms"]),grid=grid))

html = Path(__file__).with_name("report.html").read_text(encoding="utf8")
if real:
    import html as markup
    with (root/"labels.csv").open(encoding="utf8") as stream:
        labels=list(csv.DictReader(stream))
    require(len(labels)==20, "target count")
    grid=report[0]["grid"]
    names=(root/"corpus.txt").read_text(encoding="utf8").splitlines()
    require(len(names)==1000, "API count")
    table=[]
    with (root/"target_ranks.csv").open("w",newline="",encoding="utf8") as f:
        w=csv.writer(f)
        w.writerow(["query","question","target_api","target_id"]+methods)
        for i,row in enumerate(labels):
            target=int(row["target_id"])
            require(row["target_api"]==names[target-1] and int(row["query"])==i+1,"target identity")
            ranks=[]
            for m in grid:
                ids=m["ids"][i][0]
                ranks.append(ids.index(target)+1 if target in ids else "")
            w.writerow([i+1,row["question"],row["target_api"],target]+ranks)
            table.append(ranks)
    rates=[]
    for j,m in enumerate(methods):
        found=sum(bool(row[j]) for row in table)
        rates.append(f"{m} {found}/20")
    print(", ".join(rates))
    html=html.replace("Lesson 03","Lesson 08").replace("LESSON 03","LESSON 08")
    html=html.replace("8,800 local searches over synthetic vectors","1,100 local searches over 1,000 Python docstrings embedded by Nomic")
    html=html.replace("and random integer coordinates","and 768-dimensional Nomic embeddings")
    html=html.replace('el("scenario").value="2";','el("scenario").value="0";')
    html=html.replace('<h2>Which neighbors did the graph miss?</h2>',
        '<h2>Did the expected API appear in the top five?</h2><p>'+markup.escape("  /  ".join(rates))+
        '</p><p class="note">Each question has one intended API. Other passages may also answer it. These counts measure a different outcome from agreement with brute force.</p><p><a href="target_ranks.csv">Inspect all 20 targets</a></p><h2>Which neighbors did the graph miss?</h2><p id="question"></p>')
    html=html.replace('function render(){','const labels='+json.dumps(labels).replace("<",r"\u003c")+';\nfunction render(){')
    html=html.replace(' const exact=',""" el("question").textContent=labels[q].question+'   Target '+labels[q].target_api+' (ID '+labels[q].target_id+')';
 const exact=""")
(root/"index.html").write_text(html.replace("__RESULTS__",json.dumps(report).replace("<","\\u003c")),encoding="utf8")
print(f"Verified {len(timings)*11} trials, {len(queries)} per-query summaries and {len(summary)} comparisons. Open",root/"index.html")
