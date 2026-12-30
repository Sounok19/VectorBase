# Lesson 8 · Real embeddings and a test of our C++ HNSW

**Can we find a passage when the question uses different words?** Then, once we have 1,000 passages, how much can we speed up search before useful results disappear?

[Explore the benchmark](results/lesson-08/index.html) · [See all 20 questions and ranks](results/lesson-08/target_ranks.csv) · [Read the raw summary](results/lesson-08/summary.csv)

## 1. Start locally

Run commands from the VectorBase directory. In this workspace the portable CPU runtime and model live under ../../work/ollama. No system installation is needed. Check the local service first.

~~~powershell
Invoke-RestMethod http://127.0.0.1:11434/api/tags | Select-Object -ExpandProperty models
~~~

If the connection fails, run the following in a separate PowerShell window. Leave it open while working. Ctrl+C stops the service.

~~~powershell
.\serve-local.ps1
~~~

On another machine with a running Ollama installation, use `ollama pull nomic-embed-text`. The portable runtime lives outside this source folder. If the model version differs from the sample, create a fresh library in step 2. The supplied binaries are already built. Use `.\build-local.ps1` to rebuild and run the tests in this workspace.

## 2. Make text searchable by meaning

Try the [pre-indexed library](samples/course8.sqlite) first.

~~~powershell
$q = "Why are two programs stuck waiting for each other?"
python embeddings.py semantic samples/course8.sqlite $q -k 1
~~~

The first hit was **CS301.pdf, page 3**, cosine similarity 0.701323. It explains how processes hold resources and wait for each other in a cycle. The question never says "deadlock". The similarity is a geometric score. It does not mean the passage has a 70% probability of being correct.

Now reproduce it from scratch. PDF ingestion uses the dependency in requirements-ingest.txt.

~~~powershell
$db = "lesson8-$([guid]::NewGuid().ToString('N')).sqlite"
python ingest.py --db $db samples/CS301.pdf samples/notes.txt
python embeddings.py index $db
python embeddings.py index $db
~~~

* Lesson 7 creates three passages with source locations. BM25 can already search their words.
* [embeddings.py](embeddings.py) reads only rows whose embedding is missing. The second index command makes no inference requests.
* [local_embeddings.py](local_embeddings.py) sends up to 16 texts per call to the local [Ollama embedding API](https://docs.ollama.com/api/embed). Each output is a list of 768 numbers. The model learned to place related text near each other. We use the whole vector to compare meaning.
* Following [Nomic's retrieval instructions](https://huggingface.co/nomic-ai/nomic-embed-text-v1.5), we prepend `search_document: ` to a passage and `search_query: ` to a question. These prefixes tell the model which role the text plays. They leave the stored source and BM25 query unchanged.
* The client disables silent truncation and checks count, dimensions, finite values and unit length. For oversized passages, reimport with smaller chunks. Word counts and model token counts can differ.
* [The C++ worker](src/embedding_worker.cpp) passes the vectors to [SQLite storage](src/storage.cpp). Each vector takes 768 × 4 = 3,072 bytes before database overhead. The library stores the model name, digest and width. Two models can both output 768 numbers and give them different meanings.
* The C++ transaction checks the ID, text and missing-vector status of each row before updating. If a passage changed during inference, the write rolls back. Rerun index after importing more documents. The client currently buffers all pending vectors before saving, which limits large imports.

## 3. Ask the same question three ways

~~~powershell
python embeddings.py scan $db $q -k 1
python embeddings.py semantic $db $q -k 1
python embeddings.py hybrid $db "CS301 circular wait" -k 1
~~~

**Scan** compares the question with every vector. **Semantic** walks our C++ HNSW graph with efSearch 50. Both use cosine similarity. **Hybrid** combines BM25 and HNSW rankings with Lesson 6's reciprocal rank fusion. In the example, passage 2 ranked first in both lists. Its RRF score was 1/61 + 1/61 = 0.032787.

Ollama embeds each new question. SQLite preserves the passage vectors across runs. This CLI starts a new worker and reconstructs in-memory indexes on opening the library. A long-running service could reuse those indexes. These commands return source passages. Answer generation comes later.

## 4. Measure the search engine

Three passages make an easy demo. For the experiment, [real_inputs.py](benchmarks/real_inputs.py) collected 1,000 API names with short Python standard-library docstrings and embedded 20 separately written questions. Each question has one intended API included in the corpus. This is a small curated test with 980 other entries. It is separate from the course notes.

[The C++ benchmark](benchmarks/benchmark.cpp) used identical 768D inputs for every method. We requested five results, fixed the graph seed at 42, M at 12 and efConstruction at 100. Each method got one warm-up per question and 11 timed runs in rotating order. That gives 220 timings per method, with only 20 distinct questions. Each question counts once toward quality.

| Method | Median ms | p95 ms | Median speedup | Recall@5 | Intended API in top 5 |
|---|---:|---:|---:|---:|---:|
| Scan | 1.411 | 4.483 | 1.00× | 100% | 20/20 |
| KD-tree | 1.641 | 3.509 | 0.86× | 100% | 20/20 |
| HNSW ef=5 | 0.180 | 0.484 | 7.84× | 57% | 12/20 |
| HNSW ef=15 | 0.289 | 0.771 | 4.88× | 74% | 16/20 |
| HNSW ef=50 | 0.703 | 1.635 | 2.01× | 89% | 19/20 |

**Read one row.** At efSearch 50, half the timed calls took at most 0.703 ms and 95% took at most 1.635 ms. The graph recovered 89 of the 100 exact neighbor positions across all questions. It returned the intended API at least once in the first five results for 19 questions. Multiple APIs can be useful, so this last measure is a limited relevance check.

**See a failure.** Select query 19 in the dashboard. "Convert a dictionary of parameters to a query string." Scan ranked urllib.parse.urlencode (ID 471) first. HNSW at 50 matched three of the five exact IDs and still missed 471. That is 60% recall on this question and zero credit for the intended answer. Even high average recall can hide important misses.

**What does efSearch change?** It controls the size of the candidate list during graph exploration. A wider search gives the algorithm more chances to find a better path. It can visit more than 50 nodes with efSearch 50. The requested output stays at five.

**Compare with Lesson 3.** At the same size, dimensions, cosine metric and efSearch 50, the [random benchmark](results/lesson-03/summary.csv) scored 57% recall. This corpus scored 89%. Real texts can form groups of related meanings that are easier to navigate. The experiment changed both documents and questions, so we cannot isolate a cause or promise this improvement elsewhere.

**What would I deploy?** For 1,000 documents and occasional queries, scan is a good default if completeness matters. HNSW at 50 saved about 0.71 ms per search and missed one intended API. It also took about 1.28 seconds to build. At a strict 90% recall target none of the tested HNSW settings qualify. Try wider search on more questions and graph seeds before choosing a production setting.

The table times warm, single-caller C++ search only. Embedding and writing the inputs took about 195 seconds for passages and 1.41 seconds for batched questions. These are separate preparation costs. The timings exclude model calls, SQLite loading, graph construction and application startup. See [machine and settings](results/lesson-08/config.txt) and [model and corpus identity](results/lesson-08/embedding.json).

## 5. Reproduce the experiment

Open the saved report without starting Ollama, or audit the existing timings and regenerate it.

~~~powershell
python benchmarks/report.py results/lesson-08
Invoke-Item results/lesson-08/index.html
~~~

To generate fresh embeddings and rerun with Ollama, use CPython 3.12.6 for the closest corpus match. Other versions may include different docstrings. Use new directories to preserve existing runs.

~~~powershell
$run = [guid]::NewGuid().ToString("N")
python benchmarks/real_inputs.py "inputs-$run"
.\vector_bench.exe "results/$run" "inputs-$run"
python benchmarks/report.py "results/$run"
Invoke-Item "results/$run/index.html"
~~~

In this workspace you can skip the first Python command and use `../../work/real8` as the input directory for vector_bench.exe to reuse the measured vectors. The saved report also contains inputs.csv with all document and question coordinates. Timing varies with machine load.

## Interview answer

“I used Ollama to encode text and wrote the retrieval engine in C++. I compared HNSW against exhaustive cosine search on 1,000 real document vectors. Widening the graph search improved recall from 57% to 89% while increasing median latency from 0.18 to 0.70 milliseconds. I also checked whether the expected document appeared, because matching the exact algorithm and answering a user's question measure different things.”
