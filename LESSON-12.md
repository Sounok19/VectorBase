# Lesson 12 · Serve VectorBase with FastAPI

[HTTP routes and schemas](api.py) · [Library operations](api_library.py) · [Python client](samples/api_demo.py) · [Tests](tests/api_tests.py) · [OpenAPI contract](results/lesson-12/openapi.json) · [Recorded responses](results/lesson-12/example.json)

**Goal** — Let a client upload files, search, ask a question and inspect evidence through HTTP. The client never needs to know the local path to a database, how to invoke a C++ worker or how to format a prompt.

## 1. Start the service

Run these commands from the VectorBase directory. This workspace already has the Python packages, compiled workers, portable Ollama and models. For a new Python environment install the dependencies with `python -m pip install -r requirements-api.txt`. To rebuild the C++ workers in this workspace use `.\build-local.ps1`.

In one PowerShell window check the model server.

~~~powershell
Invoke-RestMethod http://127.0.0.1:11434/api/tags
~~~

If it is stopped, run `.\serve-local.ps1` there. In a separate window start the API and leave that window open.

~~~powershell
.\serve-api.ps1
~~~

This launches `python -m uvicorn api:app --host 127.0.0.1 --port 8000 --workers 1 --no-access-log`. Uvicorn listens for HTTP requests. FastAPI selects a Python function for each route. Pydantic validates the request fields and describes the response format. Ctrl+C stops the server.

Open [Swagger UI](http://127.0.0.1:8000/docs). Expand GET /health, choose **Try it out**, then **Execute**. The default embedding and answer models plus all three workers are needed for ready status. The 3B model is optional. Health checks availability without running inference. Interactive docs may need network access to load the standard Swagger UI assets. The PowerShell examples work against the local server directly.

## 2. Learn the seven operations

| Method and path | Example purpose | Success |
|---|---|---|
| GET /health | Inspect Ollama, local models and workers | 200 |
| POST /documents | Upload one PDF or UTF-8 TXT as multipart field file | 201 and Location header |
| GET /documents | List IDs, filenames, upload times and passage counts | 200 |
| GET /documents/{document_id} | Inspect stored text, ordered by chunk number | 200 |
| DELETE /documents/{document_id} | Permanently remove a file's records and passages | 204, empty body |
| POST /search | Retrieve ranked passages without generating an answer | 200 |
| POST /ask | Get a generated answer, citations and timings | 200 |

GET reads information. POST submits a file or a structured question. DELETE removes the selected record. A method and path together identify the operation. That is why GET and POST can share /documents.

## 3. Upload and inspect documents

The sample library in this workspace already has CS301.pdf and notes.txt. Check the list before uploading. Filenames are unique ignoring case. If starting from a fresh checkout, upload the samples first.

~~~powershell
$base = "http://127.0.0.1:8000"
Invoke-RestMethod "$base/documents"
curl.exe -F "file=@samples/CS301.pdf" "$base/documents"
curl.exe -F "file=@samples/notes.txt" "$base/documents"
Invoke-RestMethod "$base/documents/1?offset=0&limit=20" | ConvertTo-Json -Depth 6
~~~

Use the returned document ID in your own library. A document represents one uploaded file. A passage represents a chunk within it. Document 1 in the demo has two passages. Passage 2 is on PDF page 3. For text files, citations use line ranges. The detail endpoint defaults to 20 passages per request and allows up to 100. A zero page or line field means it does not apply.

The multipart request carries the filename and file contents. The server checks the 10 MiB file limit, extracts text, and uses the C++ chunker with 500-word windows and 50-word overlap. It makes a temporary SQLite copy, inserts the new chunks and generates missing Nomic vectors. It replaces the live file only after indexing succeeds. Temporary files are removed afterward. The database retains extracted text, source metadata and vectors. It does not archive the original PDF.

## 4. Compare search with generation

In a third terminal, after starting the API, try the read-only demo.

~~~powershell
python samples/api_demo.py
~~~

Or make the two HTTP requests yourself.

~~~powershell
$base = "http://127.0.0.1:8000"
$body = @{
    question = "How can I prevent circular wait?"
    mode = "hybrid"
    k = 3
} | ConvertTo-Json

$search = Invoke-RestMethod "$base/search" -Method Post -ContentType "application/json" -Body $body
$search.hits | Select-Object rank, document_id, passage_id, filename, location
$reply = Invoke-RestMethod "$base/ask" -Method Post -ContentType "application/json" -Body $body
$reply.answer
$reply.citations
~~~

Search embeds the question and invokes the C++ worker. Semantic mode walks HNSW. Hybrid mode combines HNSW and BM25 ranks with RRF. The JSON includes rank and passage text. The ask operation repeats retrieval, supplies context to Qwen and validates its supporting quotes. Each citation has a number, document ID, passage ID, filename, location and quote. This lets a future UI open the right source without parsing the answer string.

For Lesson 11 controls try this JSON in POST /ask.

~~~json
{
  "question": "How can I prevent circular wait?",
  "mode": "semantic",
  "k": 1,
  "model": "qwen2.5:1.5b",
  "prompt": "focused"
}
~~~

Both routes accept a nonblank question up to 1,000 UTF-8 bytes, mode hybrid or semantic, and integer k from 1 to 5. Defaults are hybrid and 3. Only /ask accepts model and prompt. Defaults are qwen2.5:1.5b and original. Other options are qwen2.5:3b and focused.

## 5. Interpret the response

The live course demo returned "A consistent order for acquiring locks can prevent circular wait. [1]" with CS301.pdf, page 3, passage 2. Both search modes ranked that passage first. After restarting the server, both documents were still present. The repeat answer took 0.52 seconds for retrieval and 2.16 seconds for generation and checks. These sample timings exclude network overhead and vary with model loading.

| JSON status | Meaning | Suggested UI behavior |
|---|---|---|
| answered | The answer passed the quote checks | Show the answer with clickable sources |
| abstained | The pipeline judged the evidence insufficient | Ask for relevant documents or a clearer question |
| blocked | Validation failed or generation was incomplete | Show the fallback message and no sources |

All three are successful HTTP requests. The status field tells the UI what happened during generation. For example, asking the course library for the capital of France returned blocked. The server omitted the model's rejected draft. A verified quotation can still be irrelevant, as Lesson 11 demonstrated.

## 6. Handle errors and deletion

| HTTP code | Example |
|---|---|
| 403 | Browser request from a different origin |
| 404 | A document ID does not exist |
| 409 | Duplicate filename or a question against an empty library |
| 411 | Missing Content-Length on POST |
| 413 | File, extracted text or request too large |
| 415 | Unsupported file extension |
| 422 | Invalid input, unreadable file or no extractable text |
| 503 / 504 | Local dependency unavailable or operation timed out |

For a safe deletion exercise, create a disposable document in PowerShell. Delete only the ID returned for that document. The C++ library removes its passages through SQLite foreign-key cascading. This leaves the uploaded source on your computer intact.

~~~powershell
$base = "http://127.0.0.1:8000"
$name = "practice-$([guid]::NewGuid().ToString('N')).txt"
$created = curl.exe --fail -sS -F "file=@samples/notes.txt;filename=$name" "$base/documents" | ConvertFrom-Json
if ($created.id -and $created.filename -eq $name) {
    Invoke-RestMethod "$base/documents/$($created.id)" -Method Delete
}
~~~

## 7. Scope and verification

This service is for a trusted local user. It listens on loopback, rejects cross-origin browser calls and has no user authentication or per-user isolation. Do not expose it publicly. When building the frontend, serve it from the same origin or deliberately configure the development origin. Use trusted documents. File size checks do not provide a sandbox for PDF parsing.

The service uses data/api.sqlite by default. To create another library set the server's VECTORBASE_API_DB environment variable to a fresh path before startup. Keep one process per database. A lock serializes library operations, including generation. Do not write to that file from the CLI or another server while the API is running. Whole-library staging, rebuilding indexes and synchronous inference limit scalability. Large uploads may take time. There is no background job queue.

Run `python tests/api_tests.py` for the offline API tests with real C++ workers, temporary SQLite files and simulated Ollama responses. The full build runs all 16 test suites when dependencies are installed. The recorded example came from live HTTP requests to Uvicorn and Ollama.

**Interview answer** — “I used FastAPI to expose seven operations over my C++ retrieval engine. I validate request and response fields with Pydantic. Uploads are indexed in a temporary SQLite copy so failed embedding requests leave the active library usable. I also expose citations as separate JSON objects and distinguish unsuccessful generation from HTTP errors. The current design favors a single local user.”
