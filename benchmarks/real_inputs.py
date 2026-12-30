"""Build reproducible embeddings from installed Python standard-library docstrings."""
import ast
import csv
import hashlib
import json
import platform
import sys
import sysconfig
import time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from local_embeddings import api, MODEL, embed, revision

QUESTIONS = {
    "shutil.copytree":"How do I recursively duplicate a folder and all its contents?",
    "shutil.rmtree":"How can I remove an entire directory hierarchy?",
    "json.loads":"How can I turn a JSON string into a Python object?",
    "json.dumps":"Serialize a Python object as a JSON string.",
    "random.shuffle":"How do I rearrange a list into random order in place?",
    "random.sample":"Pick several elements at random without replacement.",
    "statistics.median":"What function returns the middle value of a numerical dataset?",
    "statistics.stdev":"Calculate the sample standard deviation.",
    "textwrap.fill":"How do I break a paragraph into lines of a limited width?",
    "textwrap.dedent":"Strip shared leading spaces from a multiline string.",
    "base64.b64encode":"How can I encode binary bytes as base64?",
    "base64.b64decode":"Convert a base64 string back to raw bytes.",
    "re.findall":"Return a list of every non-overlapping regular expression match.",
    "re.sub":"Replace matching pieces of a string with a new value.",
    "glob.glob":"Find filenames matching a shell wildcard pattern.",
    "tempfile.mkdtemp":"How do I safely create a unique temporary directory?",
    "os.walk":"Traverse nested directories and enumerate files.",
    "urllib.parse.urlsplit":"Split a web address into scheme, host, path, query and fragment.",
    "urllib.parse.urlencode":"Convert a dictionary of parameters to a query string.",
    "pathlib.Path.read_text":"Open a file, read its contents as a string, then close it."
}

def dataset():
    import inspect, importlib
    selected={}
    for key in QUESTIONS:
        module,name=key.rsplit(".",1)
        fn=getattr(importlib.import_module(module),name) if module!="pathlib.Path" else Path.read_text
        selected[key]=inspect.getdoc(fn)
    base=Path(sysconfig.get_path("stdlib"))
    pool={}
    for path in sorted(base.glob("*.py")):
        if path.stem.startswith("_") or path.stem in ("sitecustomize","usercustomize"): continue
        tree=ast.parse(path.read_bytes())
        for node in tree.body:
            if not isinstance(node,(ast.FunctionDef,ast.ClassDef)) or node.name.startswith("_"): continue
            doc=ast.get_docstring(node)
            key=path.stem+"."+node.name
            if doc and len(doc.split())>=6 and key not in selected:
                pool[key]=doc
    def order(s):
        return hashlib.sha256(("42:"+s).encode()).hexdigest()
    def short(t):
        return " ".join(t.split()[:60])
    items={key:short(text) for key,text in selected.items()}
    seen=set(items.values())
    for key in sorted(pool,key=order):
        text=short(pool[key])
        if text not in seen:
            items[key]=text
            seen.add(text)
        if len(items)==1000: break
    if len(items)!=1000: raise ValueError(f"Found only {len(items)} distinct entries. Use CPython 3.12.")
    keys=sorted(items,key=order)
    return keys,[key+" — "+items[key] for key in keys]

def main(folder):
    keys,texts=dataset()
    folder.mkdir(parents=True,exist_ok=False)
    digest=revision()
    timings={}
    for name,inputs in [('passages',texts),('questions',list(QUESTIONS.values()))]:
        start=time.perf_counter()
        with (folder/(name+'.txt')).open('w',encoding='ascii') as out:
            for offset in range(0,len(inputs),16):
                vectors=embed(inputs[offset:offset+16],query=name=='questions')
                for vec in vectors: print(*vec,file=out)
                if offset%160==0: print(name,offset+len(vectors),flush=True)
        timings[name]=time.perf_counter()-start
    if digest!=revision(): raise RuntimeError('Model changed during run')
    with (folder/'labels.csv').open('w',newline='',encoding='utf8') as f:
        w=csv.writer(f)
        w.writerow(['query','question','target_id','target_api'])
        for i,(key,q) in enumerate(QUESTIONS.items(),1): w.writerow([i,q,keys.index(key)+1,key])
    (folder/'corpus.txt').write_text('\n'.join(keys),encoding='utf8')
    info=dict(python=platform.python_version(),ollama=api("version"),model=MODEL,digest=digest,
              corpus_sha256=hashlib.sha256('\n'.join(texts).encode()).hexdigest(),seconds=timings)
    (folder/'embedding.json').write_text(json.dumps(info,indent=2))
    print(info)
if __name__=='__main__': main(Path(sys.argv[1]))

