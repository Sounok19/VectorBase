"""In-process REST tests with real C++ and SQLite. Stub only Ollama responses."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from fastapi.testclient import TestClient
import api
import ask
import api_library
import local_embeddings as client

if __name__=="__main__" and len(sys.argv)==4:
    for key,path in zip(("ingest_worker","embedding_worker","storage_demo"), sys.argv[1:]):
        api_library.WORKERS[key]=Path(path)
    os.environ["VECTORBASE_EMBED_WORKER"]=sys.argv[2]
    del sys.argv[1:]

TEXT="A consistent order for acquiring locks can prevent circular wait."
BASE="http://127.0.0.1:8000"

class APITests(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.db=Path(folder.name)/"demo.sqlite"
        self.payload={"supported":True,"facts":[{"quote":TEXT,"answer":"Use consistent ordering."}]}
        self.offline=False
        def reply(route,body=None,**kw):
            if self.offline:
                raise ConnectionRefusedError()
            if route=="tags":
                return {"models":[{"name":name,"digest":"a"*64} for name in (client.MODEL,ask.MODEL,ask.LARGE)]}
            if route=="embed":
                return {"embeddings":[[1.0]+[0.0]*767 for _ in body["input"]]}
            self.assertEqual(route,"chat")
            return {"done":True,"done_reason":"stop","message":{"content":json.dumps(self.payload)}}
        self.enterContext(patch.object(client,"api",reply))
        self.enterContext(patch.object(ask,"api",reply))
        self.c=self.enterContext(TestClient(api.create_app(self.db),base_url=BASE))

    def upload(self,name="sample.txt",text=TEXT.encode()):
        return self.c.post("/documents",files={"file":(name,text)})

    def test_lifecycle(self):
        self.assertEqual(self.c.get("/health").json()["status"],"ready")
        self.assertEqual(self.c.get("/documents").json(),[])
        self.assertEqual(self.c.post("/ask",json={"question":"Why?"}).status_code,409)
        r=self.upload()
        self.assertEqual(r.status_code,201,r.text)
        self.assertEqual(r.headers["location"],"/documents/1")
        self.assertEqual(self.upload("Sample.txt").status_code,409)
        self.assertEqual(self.upload("other.txt",b"Elsewhere in the library.").status_code,201)
        with TestClient(api.create_app(self.db),base_url=BASE) as restarted:
            self.assertEqual(len(restarted.get("/documents").json()),2)
            self.assertEqual(restarted.get("/documents/1").json()["chunks"][0]["text"],TEXT)
            self.assertEqual(restarted.get("/documents/1?offset=1").json()["chunks"],[])
            for mode in ("hybrid","semantic"):
                r=restarted.post("/search",json={"question":"locks","mode":mode})
                self.assertEqual(r.status_code,200,r.text)
                self.assertEqual(len(r.json()["hits"]),2)
            deleted=restarted.delete("/documents/1")
            self.assertEqual((deleted.status_code,deleted.content),(204,b""))
            self.assertEqual(restarted.delete("/documents/1").status_code,404)
            self.assertEqual(restarted.get("/documents/1").status_code,404)
            hits=restarted.post("/search",json={"question":"locks"}).json()["hits"]
            self.assertEqual([h["document_id"] for h in hits],[2])

    def test_citation_and_private_draft(self):
        self.assertEqual(self.upload().status_code,201)
        def answer():
            return self.c.post("/ask",json={"question":"How?","mode":"semantic","k":1,
                "model":ask.LARGE,"prompt":"focused"}).json()
        result=answer()
        self.assertEqual(result["answer"],"Use consistent ordering. [1]")
        self.assertEqual(result["citations"][0]["document_id"],1)
        self.assertEqual(result["citations"][0]["quote"],TEXT)
        self.payload["facts"][0]["quote"]="A fabricated citation."
        result=answer()
        self.assertEqual((result["status"],result["citations"]),("blocked",[]))
        self.assertNotIn("fabricated",json.dumps(result))
        self.assertNotIn("consistent ordering",json.dumps(result))
        self.payload["supported"]=False
        self.assertEqual(answer()["status"],"abstained")

    def test_failure_keeps_library(self):
        self.assertEqual(self.upload().status_code,201)
        before=self.db.read_bytes()
        self.offline=True
        self.assertEqual(self.upload("next.txt").status_code,503)
        self.assertEqual(self.db.read_bytes(),before)
        self.assertEqual(self.c.get("/health").json()["status"],"degraded")
        self.assertEqual(len(self.c.get("/documents").json()),1)
        self.offline=False
        self.assertEqual(self.upload("next.txt").status_code,201)

    def test_invalid_requests(self):
        for name,content,code in [("a.txt",b"",422),("a.txt",b"\x00",422),
                                  ("a.txt",b" ",422),("a.exe",b"abc",415),
                                  ("../a.txt",b"abc",422),("a.pdf",b"abc",422)]:
            self.assertEqual(self.upload(name,content).status_code,code)
        with patch.object(api_library,"MAX_BYTES",5):
            self.assertEqual(self.upload().status_code,413)
        for bad in ({"question":"  "},{"question":"why","k":6},{"question":"why","k":True},
                    {"question":"why","model":"unknown"},{"question":"why","db":"other"}):
            self.assertEqual(self.c.post("/ask",json=bad).status_code,422)
        self.assertEqual(self.c.get("/documents",headers={"origin":"https://example.org"}).status_code,403)
        self.assertEqual(self.c.get("/docs").status_code,200)
        self.assertIn("/ask",self.c.get("/openapi.json").json()["paths"])
        self.assertFalse(self.db.exists())

if __name__=="__main__":
    unittest.main()

