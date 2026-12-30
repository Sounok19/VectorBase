# Lesson 9 · Generate answers with citations using local Ollama

**Goal** — Ask a question about your documents, read a short answer, then check the exact passage behind it.

## 1. Try it

From the VectorBase folder, use the pre-indexed Lesson 8 library. If the local server is stopped, open a separate PowerShell window and run `.\serve-local.ps1` there. Leave it open.

~~~powershell
$db = "samples/course8.sqlite"
python ask.py $db "How can I prevent circular wait?"
python ask.py $db "What is the capital of France?"
~~~

The first question has evidence in the course PDF. The second is a question an LLM may know from training, yet these documents contain no such evidence. A document assistant should abstain in that case.

The portable server and model files live in ../../work/ollama, outside this source folder. With a separate Ollama installation, run `ollama pull nomic-embed-text` and `ollama pull qwen2.5:1.5b` on the local server. If the embedding model digest differs, create a new library. Rebuild with `.\build-local.ps1` in this workspace if you have an older C++ worker.

## 2. Follow a question through the code

| Stage | Operation | Where to look |
|---|---|---|
| Retrieve | Embed the question with Nomic and combine vector and keyword matches using RRF | [embeddings.py](embeddings.py), [C++ worker](src/embedding_worker.cpp) |
| Augment | Place the question and selected passages in the model's input | [prepare in ask.py](ask.py) |
| Generate | Ask Qwen for up to two short answers, each paired with evidence | [generate in ask.py](ask.py) |
| Cite | Find each quote in the supplied text and attach the stored source location | [render in ask.py](ask.py) |

**Why two models?** Nomic maps text into 768 numbers so the search engine can compare meanings. Qwen writes sentences. Adding documents changes the SQLite library and the context supplied at question time. No model weights change.

**Why use hybrid search?** A course code like CS301 benefits from keyword matching. A phrase like "programs stuck waiting" benefits from semantic similarity. RRF combines positions from both rankings. Inspect the same retrieval separately with this command.

~~~powershell
python embeddings.py hybrid $db "How can I prevent circular wait?" -k 3
~~~

**What goes into the prompt?** The C++ worker returns the text, passage ID and location for each hit. The Python client keeps the locations and sends only the question and passage text to the loopback Ollama server. It requests three hits by default. Use `-k 1` to `-k 5` to change the retrieval depth. The serialized user message is capped at 6,000 UTF-8 bytes. Lower-ranked passages can be omitted. An oversized first hit raises an error so you can reimport with smaller chunks. Bytes and model tokens are different units.

## 3. Understand the citation contract

We use [Ollama structured outputs](https://docs.ollama.com/capabilities/structured-outputs) with a JSON schema over the [chat API](https://docs.ollama.com/api/chat). For each fact the model supplies an answer and a supporting quote. For missing evidence it should return `{"supported":false,"facts":[]}`.

The application looks for a case-sensitive match after normalizing whitespace and nonprinting characters. It requires 12 to 300 characters, uses the first matching supplied passage, and generates the bracket number and source line itself. The number [1] means the first citation in this answer. The passage ID is the persistent SQLite identifier. One passage may support several distinct quotes.

If a quote fails to match, an answer contains its own bracket citation, or the model output is incomplete, the application withholds the entire answer. A verified quote establishes where the text came from. A model can still draw a wrong conclusion from a genuine quote. Check the displayed evidence, particularly for negations, numbers and exceptions.

## 4. What happened in the live test?

| Question | Observed behavior with Qwen2.5 1.5B |
|---|---|
| How can I prevent circular wait? | Recommended a consistent order for acquiring locks. Cited CS301.pdf, page 3, passage 2. |
| What is a deadlock? | Explained the cycle of processes holding and waiting for resources. Cited the same passage. |
| What is the capital of France? | The quote check withheld the output. No citation was shown. |
| What is the exam date for CS301? | The quote check withheld the output. No citation was shown. |

During development, the model once cited an entire page to claim the exam date was absent. We added an explicit support flag, a quote length limit and a fallback for common English phrases indicating missing information. These heuristics can reject useful answers or miss misleading ones. The two withheld results above came from validation failures. That differs from a clean model decision that evidence is missing.

The prevention question took 0.48 seconds for embedding plus retrieval and 5.53 seconds for generation plus checks on one repeat run. These numbers vary with model loading and machine activity. Lesson 8 measured only the in-memory C++ search. Four questions are a smoke test, not an accuracy benchmark.

## 5. Use your own notes

~~~powershell
$db = "lesson9-$([guid]::NewGuid().ToString('N')).sqlite"
python ingest.py --db $db samples/CS301.pdf samples/notes.txt
python embeddings.py index $db
python ask.py $db "What is a deadlock?"
~~~

Replace the sample paths with your PDF or TXT files. Run ingest and index when adding sources. Repeat only the last command for new questions. This is a single-question CLI with no conversation memory. You can run the [citation tests](tests/answer_tests.py) offline using `python tests/answer_tests.py`.

## 6. Interview takeaway

“I built a local RAG pipeline. My C++ engine retrieves passages using BM25 and HNSW, and reciprocal rank fusion combines their rankings. I send the top passages to Qwen through Ollama. The model proposes a short answer and evidence. My application checks each quote against the supplied text and uses SQLite metadata for the citation. That verifies the source of the quote. Checking whether the quote logically supports the answer is a separate evaluation problem.”
