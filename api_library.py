"""Single-process owner of the local API library. Keep CLI and benchmark files separate."""
from contextlib import closing, contextmanager
import os
from pathlib import Path
import sqlite3
import subprocess
from tempfile import TemporaryDirectory
from threading import Lock
from types import SimpleNamespace
import time

import ask
import embeddings
import ingest

ROOT = Path(__file__).resolve().parent
MAX_BYTES = 10 * 1024 * 1024
EXT = ".exe" if os.name == "nt" else ""
WORKERS = {name: ROOT/(name+EXT) for name in ("ingest_worker","embedding_worker","storage_demo")}


class LibraryError(Exception):
    def __init__(self, status, message):
        self.status = status
        super().__init__(message)


@contextmanager
def reader(path):
    with closing(sqlite3.connect(path.as_uri()+"?mode=ro",uri=True)) as db:
        db.row_factory = sqlite3.Row
        if db.execute("PRAGMA application_id").fetchone()[0] != 0x56424331:
            raise LibraryError(500, "Unexpected library format.")
        yield db


def documents(path):
    if not path.is_file():
        return []
    with reader(path) as db:
        return [dict(r) for r in db.execute("""
            SELECT d.id,d.filename,d.type,d.created_at,count(p.id) AS passages
            FROM documents d LEFT JOIN passages p ON d.id=p.document_id
            GROUP BY d.id ORDER BY d.id""")]


def validate_name(name):
    if (not name or len(name)>180 or name!=name.strip() or not name.isprintable()
            or any(c in name for c in '/\\:*?"<>|')):
        raise LibraryError(422,"Provide a plain filename without paths or control characters.")
    suffix = Path(name).suffix.lower()
    if suffix not in (".pdf",".txt"):
        raise LibraryError(415,"Upload a PDF or UTF-8 TXT file.")
    return suffix


def worker(name, *args, packet=None):
    if not WORKERS[name].is_file():
        raise LibraryError(503,"Build the VectorBase C++ workers first.")
    return subprocess.run([str(WORKERS[name]),*args],input=packet,capture_output=True,timeout=120)


class Library:
    def __init__(self, path):
        self.path = path.resolve()
        self.lock = Lock()

    def list(self):
        with self.lock:
            return documents(self.path)

    def find(self, doc_id):
        doc = next((d for d in documents(self.path) if d["id"]==doc_id),None)
        if not doc:
            raise LibraryError(404,"Document not found.")
        return doc

    def detail(self, doc_id, offset, limit):
        with self.lock:
            doc = self.find(doc_id)
            with reader(self.path) as db:
                doc["chunks"] = [dict(r) for r in db.execute("""
                    SELECT id,ordinal,text,page,first_line,last_line FROM passages
                    WHERE document_id=? ORDER BY ordinal LIMIT ? OFFSET ?""",(doc_id,limit,offset))]
            return doc

    def remove(self, doc_id):
        with self.lock:
            self.find(doc_id)
            result=worker("storage_demo",str(self.path),"delete",str(doc_id),"--yes")
            if result.returncode:
                raise LibraryError(500,"Document deletion failed.")

    def upload(self, name, data):
        suffix = validate_name(name)
        if not data:
            raise LibraryError(422,"The file is empty.")
        if len(data)>MAX_BYTES:
            raise LibraryError(413,"The maximum file size is 10 MiB.")
        self.path.parent.mkdir(parents=True,exist_ok=True)
        with TemporaryDirectory(dir=self.path.parent) as folder:
            # The browser filename is metadata only. It never becomes a disk path.
            source = Path(folder)/("source"+suffix)
            source.write_bytes(data)
            try:
                blocks = ingest.extract(source)
            except Exception as exc:
                raise LibraryError(422,"Upload a readable, unlocked PDF or UTF-8 text.") from exc
            if not any(b.strip() for b in blocks):
                raise LibraryError(422,"No extractable text. Scanned PDFs need OCR.")
            if sum(len(b.encode()) for b in blocks)>MAX_BYTES:
                raise LibraryError(413,"Extracted text exceeds 10 MiB.")
            staged = Path(folder)/"stage.sqlite"
            with self.lock:
                if any(d["filename"].casefold()==name.casefold() for d in documents(self.path)):
                    raise LibraryError(409,"Filename already exists. Rename the upload or delete the old document.")
                if self.path.exists():
                    with reader(self.path) as src, closing(sqlite3.connect(staged)) as dst:
                        src.backup(dst)
                options=SimpleNamespace(db=staged,preview=False,words=500,overlap=50)
                result=worker("ingest_worker",packet=ingest.packet(Path(name),blocks,options))
                if result.returncode:
                    raise LibraryError(422,"Document could not be chunked or indexed.")
                embeddings.run("index", staged)
                model,pending=embeddings.read_library(staged)
                if not model or pending:
                    raise LibraryError(503,"Embedding did not finish. The library is unchanged.")
                saved=documents(staged)[-1]
                os.replace(staged,self.path)
                return saved

    def owners(self):
        with reader(self.path) as db:
            return dict(db.execute("SELECT id,document_id FROM passages"))

    def require_documents(self):
        if not documents(self.path):
            raise LibraryError(409,"Upload a document first.")

    def search(self, query, mode, k):
        with self.lock:
            self.require_documents()
            start=time.perf_counter()
            action={"hybrid":"context","semantic":"semantic_context"}[mode]
            hits=list(ask.decode(embeddings.run(action,self.path,query,k)))
            owners=self.owners()
            return dict(mode=mode,hits=[
                dict(rank=i,document_id=owners[p.pid],passage_id=p.pid,filename=p.filename,
                     location=p.location,text=p.text) for i,p in enumerate(hits,1)],
                retrieval_s=time.perf_counter()-start)

    def answer(self, question, mode, k, model, prompt):
        with self.lock:
            self.require_documents()
            trace={}
            result,retrieval,generation=ask.pipeline(self.path,question,k,mode,trace,
                                                     model=model,prompt=prompt)
            status={ask.UNKNOWN:"abstained",ask.INVALID:"blocked"}.get(result,"answered")
            citations=trace.get("citations",[])
            if citations:
                owners=self.owners()
                for c in citations:
                    c["document_id"]=owners[c["passage_id"]]
            return dict(status=status,answer=trace.get("answer",result),citations=citations,
                        mode=mode,model=model,prompt=prompt,k=k,retrieval_s=retrieval,
                        generation_s=generation,total_s=retrieval+generation)
