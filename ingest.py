"""Extract locally. C++ performs chunking, indexing and the SQLite transaction."""
import argparse
from pathlib import Path
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parent

def normalize(text):
    if "\x00" in text:
        raise ValueError("Binary data detected. Save the document as UTF-8 text.")
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    return "".join(" " if ch.isspace() and ch != "\n" else ch for ch in text)

def extract(path):
    if path.suffix.lower() == ".txt":
        return [normalize(path.read_text(encoding="utf-8-sig"))]
    if path.suffix.lower() != ".pdf":
        raise ValueError("Unsupported format. Choose a .pdf or UTF-8 .txt file.")
    try:
        from pypdf import PdfReader
    except ImportError as e:
        raise ValueError("Install the PDF reader with python -m pip install -r requirements-ingest.txt") from e
    with path.open("rb") as f:
        reader = PdfReader(f)
        if reader.is_encrypted:
            raise ValueError("Encrypted PDF. Export an unlocked copy before importing.")
        return [normalize(page.extract_text() or "") for page in reader.pages]

def packet(path, blocks, args):
    data = bytearray()
    def number(n):
        data.extend(f"{n}\n".encode("ascii"))
    def field(text):
        raw = text.encode("utf-8")
        number(len(raw))
        data.extend(raw)
    number(int(args.preview))
    number(int(path.suffix.lower()==".pdf"))
    number(args.words)
    number(args.overlap)
    field(str(args.db.resolve()) if args.db else "")
    field(path.name)
    number(len(blocks))
    for block in blocks:
        field(block)
    return data

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--db", type=Path, help="SQLite library to import into")
    target.add_argument("--preview", action="store_true", help="print chunks without saving")
    parser.add_argument("--words", type=int, default=500)
    parser.add_argument("--overlap", type=int, default=50)
    parser.add_argument("files", type=Path, nargs="+")
    args = parser.parse_args()
    if not 0 <= args.overlap < args.words <= 100000:
        parser.error("Require 0 <= overlap < words <= 100000.")
    worker = Path(os.environ.get("VECTORBASE_WORKER", ROOT / ("ingest_worker.exe" if os.name=="nt" else "ingest_worker")))
    if not worker.is_file():
        parser.error("Build ingest_worker or set VECTORBASE_WORKER to its path.")
    failed = False
    for path in args.files:
        try:
            if args.db and path.resolve() == args.db.resolve():
                raise ValueError("Choose a database path separate from the source.")
            blocks = extract(path)
            proc = subprocess.run([str(worker)],input=packet(path,blocks,args),capture_output=True)
            if proc.returncode:
                raise ValueError(proc.stderr.decode("utf-8","replace").strip() or "Ingestion failed")
            print(proc.stdout.decode("utf-8").replace("\r\n","\n"),end="")
        except Exception as exc:
            failed = True
            print(f"{path}: {exc}", file=sys.stderr)
    return int(failed)

if __name__ == "__main__":
    sys.exit(main())
