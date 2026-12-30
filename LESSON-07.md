# Lesson 7. How can a search result point to the right page?

The importer reads local text PDFs and UTF-8 TXT files. Preview the passages
before committing them, then use BM25 to find them after restarting.
This lesson stops at searchable text. Ollama embeddings are the next step.

## 1. Run a local demonstration

Use PowerShell in VectorBase. The included Windows binaries are ready to run.
Python 3.10+ and pypdf are used for the PDF demo. The library is already
installed on this machine. On another machine install it with
`python -m pip install -r requirements-ingest.txt`. TXT needs only Python's
standard library and the C++ worker.

~~~powershell
python ingest.py --preview --words 8 --overlap 2 samples/notes.txt
python ingest.py --preview samples/CS301.pdf

$db = "lesson7-$([guid]::NewGuid().ToString('N')).sqlite"
python ingest.py --db $db samples/CS301.pdf samples/notes.txt
.\storage_demo.exe $db list
.\storage_demo.exe $db keyword "circular wait"
.\storage_demo.exe $db show 2
~~~

The first two commands write nothing to SQLite. Each later command starts
a new process. The search returns PDF page 3 and TXT lines 1 to 8.
The keyword command matches individual terms, not an exact phrase. In the
TXT file they occur in different sentences. Check the source yourself in
[CS301.pdf](samples/CS301.pdf) and [notes.txt](samples/notes.txt).

## 2. Extract the text

[ingest.py](ingest.py) reads TXT with strict UTF-8 decoding, accepts a BOM
and normalizes line endings. For PDF it calls pypdf once per physical page,
retaining empty page slots. It rejects encrypted PDFs and unsupported extensions.
The script sends the filename and length-prefixed UTF-8 blocks over a local
pipe to [ingest_worker](src/ingest_worker.cpp). It runs no web service.
The worker limits the input fields to 64 MiB combined and 100,000 pages.
Extraction runs before that check. Use trusted local files.

## 3. Slide a window over words

Read [split_document](src/ingestion.cpp). A word here is a whitespace-delimited
span. BM25 splits punctuation into terms later. Embedding model tokens are
another unit entirely. Set window length W and overlap O with 0 <= O < W.
Advance by W - O. The defaults are 500 and 50. The small preview uses 8 and 2.

| Passage | Word indices | Original lines |
|---:|---:|---:|
| 1 | 1–8 | 1–2 |
| 2 | 7–14 | 2–5 |
| 3 | 13–20 | 5–6 |
| 4 | 19–26 | 6–8 |
| 5 | 25–28 | 8–8 |

Passage 1 ends with “limited resources” and passage 2 begins with those same
words. Blank line 3 still counts. The final passage contains only four words.
No padding is needed. At exactly 500 words the algorithm emits just one passage.
At 951 words, it emits 1–500, 451–950 and 901–951.

The deque holds start offsets, end offsets and line numbers. When a new word
arrives and the window is full, emit one substring and pop from the front
until only the overlap remains. Push the new word. Emit the final nonempty
window once. Delaying the slide until another word exists prevents an extra
passage made entirely of old words. Each PDF page starts a fresh deque.
Page boundaries protect attribution but may split a sentence across pages.

For B input bytes and S bytes of emitted passage text, chunking costs O(B+S)
time and O(W) temporary word offsets. The complete pipeline also holds the
extracted blocks and output passages in memory. Larger overlap increases S
and can make near-duplicate results occupy several of the top positions.

## 4. Store the source location

[Library::insert_text](src/storage.cpp) saves one document and its passages in
a single transaction. A passage has a document ID, stable passage ID, ordinal,
text and either a PDF page number or an inclusive TXT line range. The original
file is not copied. Blank PDF pages trigger a warning. A PDF with no extractable
text is rejected. Scans need OCR first. Multi-column layouts, tables and reading
order depend on the PDF extractor.

Schema v2 permits NULL in the embedding column. Earlier v1 files are upgraded
inside the first successful text import transaction. Earlier executables will
reject v2. Use a fresh practice database to keep an older library unchanged.
The BM25 index includes all passages. Vector indexes include only rows with
stored vectors. A text-only library has no embedding model yet. The current
manual-data hybrid demo cannot supply semantic results for these new passages.

For multiple files each import commits separately. If a later file fails,
previously committed documents remain. The command reports the error, continues
with the remaining files and returns a nonzero status. Importing the same file
twice creates two documents. The current keyword tokenizer supports ASCII
letters and digits, even though UTF-8 passage text is preserved.

## 5. Test and explain

Use `.\build-local.ps1` to rebuild and run the tests. For a separate CMake
build, set VECTORBASE_WORKER to the absolute path of the built ingest_worker
binary before running ingest.py. CTest includes file tests when Python is
available and the PDF cases when pypdf is installed at configure time.

- [Window tests](tests/ingestion_tests.cpp) cover boundary lengths, overlap,
  page isolation, transaction rollback and mixed vector states.
- [File tests](tests/ingest_files.py) cover UTF-8, invalid files, an older
  schema, page numbering, reopening and deletion.

Try explaining why the first two passages can share words but never share a
PDF page boundary. Then predict what happens if overlap equals the window size.
The stride becomes zero, so both the CLI and C++ reject the configuration.
