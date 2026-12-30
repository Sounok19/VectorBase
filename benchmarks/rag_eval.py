"""Paired local RAG experiment. Usage: python benchmarks/rag_eval.py results/my-run"""
from pathlib import Path
import json
import platform
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import ask

def run(out):
    out = out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    data = json.loads(Path(__file__).with_name("campus.json").read_text(encoding="utf8"))
    docs = out/"documents"
    docs.mkdir()
    for label, text in data["documents"].items():
        (docs/(label+".txt")).write_text(text, encoding="utf8")
    db = out/"campus.sqlite"
    start = time.perf_counter()
    subprocess.run([sys.executable, ROOT/"ingest.py", "--db", db, *sorted(docs.glob("*.txt"))],
                   check=True, stdout=subprocess.DEVNULL)
    ask.embeddings.run("index", db)
    data["setup_s"] = time.perf_counter()-start
    data["models"] = {m["name"]:m["digest"] for m in ask.api("tags")["models"]
                      if m["name"] in (ask.MODEL, ask.embeddings.MODEL)}
    data.update(ollama=ask.api("version"), python=platform.python_version(), k=3,
                cpu=platform.processor(), platform=platform.platform())
    (out/"fixture.json").write_text(json.dumps(data, indent=2), encoding="utf8")
    modes = ["semantic","hybrid"]
    for mode in modes:
        ask.pipeline(db,"Where is student orientation?",3,mode)
    with (out/"runs.jsonl").open("x",encoding="utf8") as log:
        for i, (question, _, _) in enumerate(data["cases"],1):
            for mode in (modes if i%2 else modes[::-1]):
                trace = dict(case=i, mode=mode, question=question)
                ask.pipeline(db,question,3,mode,trace)
                print(json.dumps(trace),file=log,flush=True)
                print(i,mode,round(trace["total_s"],2),trace["result"].splitlines()[0],flush=True)
    subprocess.run([sys.executable, Path(__file__).with_name("rag_report.py"), out], check=True)

if __name__ == "__main__":
    run(Path(sys.argv[1]))
