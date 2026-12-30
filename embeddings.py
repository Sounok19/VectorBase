"""Backfill Lesson 7 libraries or run natural-language searches locally."""
import argparse
import os
from contextlib import closing
from pathlib import Path
import sqlite3
import subprocess
import sys
import time
from local_embeddings import MODEL,DIMS,embed,revision

ROOT = Path(__file__).resolve().parent

def read_library(path):
    with closing(sqlite3.connect(path.as_uri()+"?mode=ro",uri=True)) as db:
        if db.execute("PRAGMA application_id").fetchone()!=(0x56424331,):
            raise ValueError("Choose a VectorBase library created with ingest.py")
        model=db.execute("SELECT model,revision,dimensions FROM library WHERE singleton=1").fetchone()
        todo=db.execute("SELECT id,text FROM passages WHERE embedding IS NULL ORDER BY id").fetchall()
        return model,todo

def run(action,path,query="",k=5):
    path=path.resolve(strict=True)
    worker=Path(os.environ.get("VECTORBASE_EMBED_WORKER",ROOT/("embedding_worker.exe" if os.name=="nt" else "embedding_worker")))
    if not worker.is_file():
        raise RuntimeError("Build embedding_worker before running embeddings")
    if action!="index" and (not query.strip() or not 1<=k<=20):
        raise ValueError("Provide a question and k from 1 to 20")
    model,rows=read_library(path)
    if model and (model[0]!=MODEL or model[2]!=DIMS):
        raise ValueError("Incompatible library. Import files into a new SQLite file without manual demo vectors.")
    if action=="index" and not rows:
        print("No pending passages. No inference requested.")
        return
    if action!="index" and (rows or not model):
        raise ValueError("Import documents and run index first.")
    digest=revision()
    if model and model[1]!=digest:
        raise ValueError("Model digest changed. Restore the original model or reimport into a new file.")
    packet=bytearray()
    def number(i):
        packet.extend(f"{i}\n".encode())
    def field(text):
        data=text.encode()
        number(len(data))
        packet.extend(data)
    def vector(v):
        packet.extend((" ".join(map(str,v))+"\n").encode("ascii"))
    field(action)
    field(str(path))
    field(digest)
    start=time.perf_counter()
    if action=="index":
        vectors=embed([text for _,text in rows])
        number(len(rows))
        for (pid,text),v in zip(rows,vectors):
            number(pid)
            field(text)
            vector(v)
    else:
        number(k)
        field(query)
        vector(embed([query],query=True)[0])
    if revision()!=digest:
        raise ValueError("Ollama model changed during inference. Retry with the original model.")
    elapsed=time.perf_counter()-start
    reply=subprocess.run([str(worker)],input=packet,capture_output=True)
    if reply.returncode:
        raise RuntimeError(reply.stderr.decode(errors="replace").strip())
    if action in ("context","semantic_context"):
        return reply.stdout
    print(reply.stdout.decode().replace("\r\n","\n"),end="")
    print(f"{MODEL} | {DIMS}D | embedding and preparation {elapsed:.3f}s")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["index","semantic","hybrid","scan"])
    parser.add_argument("db",type=Path)
    parser.add_argument("question",nargs="?",default="")
    parser.add_argument("-k",type=int,default=5)
    args=parser.parse_args()
    if args.action=="index" and args.question:
        parser.error("Index takes only a library path.")
    try:
        run(args.action,args.db,args.question,args.k)
    except (ConnectionError,TimeoutError):
        parser.exit(1,"Cannot reach local Ollama. Start serve-local.ps1 or ollama serve and retry.\n")
    except (RuntimeError,OSError,ValueError,sqlite3.Error,KeyError) as e:
        parser.exit(1,f"VectorBase: {e}\n")
if __name__=="__main__": main()
