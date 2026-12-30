"""Offline contract tests. Fake only the Ollama HTTP responses."""
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import ask
import embeddings
import local_embeddings as client

if __name__ == "__main__":
    os.environ["VECTORBASE_WORKER"], os.environ["VECTORBASE_EMBED_WORKER"] = sys.argv[1:]
    del sys.argv[1:]

unit = [1.0] + [0.0] * 767

class EmbeddingTests(unittest.TestCase):
    def test_bad_response(self):
        for reply in ([], [[1]], [[0]*768], [[float("nan")]+unit[1:]], [unit,unit]):
            with self.assertRaises(ValueError):
                client.validate(reply,1)

    def test_library(self):
        calls = []
        digest = "a"*64
        def respond(route, body=None):
            if route == "tags":
                return {"models":[{"name":client.MODEL,"digest":digest}]}
            self.assertEqual(route, "embed")
            self.assertFalse(body["truncate"])
            calls.append(body["input"])
            return {"embeddings":[unit]*len(body["input"])}

        with tempfile.TemporaryDirectory() as folder, patch.object(client,"api",respond):
            path = Path(folder)/"demo.sqlite"
            subprocess.run([sys.executable,ROOT/"ingest.py","--db",path,"--words","8",
                            "--overlap","2",ROOT/"samples/notes.txt"],check=True)
            with self.assertRaises(ValueError):
                embeddings.run("semantic",path,"waiting?")
            rows = embeddings.read_library(path)[1]
            self.assertGreater(len(rows),1)
            def race(texts):
                db = sqlite3.connect(path)
                with db:
                    db.execute("UPDATE passages SET text='changed' WHERE id=?", (rows[-1][0],))
                db.close()
                return [unit]*len(texts)
            with patch.object(embeddings,"embed",race), self.assertRaises(RuntimeError):
                embeddings.run("index",path)
            self.assertEqual(len(embeddings.read_library(path)[1]),len(rows))
            embeddings.run("index",path)
            self.assertTrue(calls[0][0].startswith("search_document: "))
            self.assertEqual(embeddings.read_library(path),((client.MODEL,digest,768),[]))
            with patch.object(client,"api",side_effect=AssertionError):
                embeddings.run("index",path)
            for mode in ("semantic","scan","hybrid"):
                embeddings.run(mode,path,"waiting?",1)
                self.assertEqual(calls[-1],["search_query: waiting?"])
            hits = list(ask.decode(embeddings.run("context", path, "waiting?", 2)))
            self.assertEqual(len(hits), 2)
            self.assertTrue(all(h.filename == "notes.txt" and h.text for h in hits))
            digest = "b"*64
            with self.assertRaisesRegex(ValueError,"digest"):
                embeddings.run("semantic",path,"waiting?")

if __name__ == "__main__":
    unittest.main()
