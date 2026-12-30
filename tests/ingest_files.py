"""Round-trip on disk, using the built binaries and independent Python SQLite reader."""
from pathlib import Path
import os, sqlite3, subprocess, sys, tempfile
from contextlib import closing

root=Path(__file__).resolve().parents[1]
worker,demo=sys.argv[1:3]
os.environ["VECTORBASE_WORKER"]=worker

def run(*args, fail=False):
    result=subprocess.run(list(map(str,args)),capture_output=True,encoding="utf8",errors="replace")
    if (result.returncode!=0)!=fail:
        raise RuntimeError((args,result.stdout,result.stderr))
    return result.stdout+result.stderr

def ingest(*args,fail=False):
    return run(sys.executable,root/"ingest.py",*args,fail=fail)

with tempfile.TemporaryDirectory(dir=Path.cwd()) as folder:
    tmp=Path(folder)
    db=tmp/"practice library.sqlite"
    notes=tmp/"College notes.TXT"
    notes.write_bytes(b"\xef\xbb\xbfFirst line\r\n\r\nUTF-8 caf\xc3\xa9\r\n")
    log=ingest("--preview",notes)
    assert "lines 1-3" in log and "café" in log and not db.exists()
    ingest("--db",db,notes)
    assert "passage=1" in run(demo,db,"keyword","first")
    assert "Awaiting embedding" in run(demo,db,"show",1)
    assert "Documents: 1" in run(demo,db,"list")
    malformed=tmp/"bad.txt"
    for raw in (b"",b" \n",b"\xff\xfe",b"a\0b"):
        malformed.write_bytes(raw)
        ingest("--db",db,malformed,fail=True)
    ingest("--db",db,tmp/"missing.txt",fail=True)
    ingest("--db",db,notes,"--overlap",500,fail=True)
    ingest("--db",db,root/"README.md",fail=True)
    with closing(sqlite3.connect(db)) as con:
        assert con.execute("SELECT text,embedding FROM passages").fetchall()==[("First line\n\nUTF-8 café",None)]
        assert con.execute("SELECT count(*) FROM documents").fetchone()==(1,)

    # Simulate a v1 database using the original NOT NULL definition.
    legacy=tmp/"legacy.sqlite"
    schema=(root/"src/schema.sql").read_text().replace("embedding BLOB CHECK","embedding BLOB NOT NULL CHECK")
    with closing(sqlite3.connect(legacy)) as con:
        con.executescript(schema+"\nPRAGMA application_id=0x56424331; PRAGMA user_version=1;")
    run(demo,legacy,"seed")
    ingest("--db",legacy,notes)
    assert "HNSW hits=4" in run(demo,legacy,"search",3,4)
    assert "passage=5" in run(demo,legacy,"keyword","first")
    with closing(sqlite3.connect(legacy)) as con:
        assert con.execute("PRAGMA user_version").fetchone()==(2,)
        assert con.execute("PRAGMA integrity_check").fetchone()==("ok",)
        assert con.execute("PRAGMA foreign_key_check").fetchall()==[]
    print("TXT import, invalid input, reopening and legacy migration passed.")
    if "--pdf" in sys.argv[3:]:
        from pypdf import PdfWriter
        pdf=root/"samples"/"CS301.pdf"
        log=ingest("--db",db,pdf)
        assert "skipped page 2" in log and "passages=2" in log
        assert "CS301.pdf page 3" in run(demo,db,"keyword","deadlock")
        for encrypted in (False,True):
            writer=PdfWriter()
            writer.add_blank_page(width=200,height=200)
            if encrypted: writer.encrypt("fixture")
            bad=tmp/"empty.pdf"
            writer.write(bad)
            message=ingest("--db",db,bad,fail=True)
            assert ("Encrypted" if encrypted else "No selectable text") in message, message
        bad.write_bytes(b"Invalid PDF")
        ingest("--db",db,bad,fail=True)
        assert "Documents: 2" in run(demo,db,"list")
        with closing(sqlite3.connect(db)) as con:
            assert con.execute("SELECT page FROM passages WHERE document_id=2 ORDER BY ordinal").fetchall()==[(1,),(3,)]
        run(demo,db,"delete",2,"--yes")
        assert "No matching terms" in run(demo,db,"keyword","deadlock")
        print("PDF extraction, original page numbers, failure isolation and deletion passed.")


