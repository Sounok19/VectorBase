# VectorBase

Local document search and question answering with a custom C++17 vector engine, SQLite, FastAPI and Ollama. Upload a PDF or TXT file, inspect ranked passages and open each answer's supporting quote in context.

![VectorBase chat with the sample library](docs/vectorbase.png)

## Quick start

Use Python 3.12, CMake, a C++17 toolchain and a running Ollama server. The commands below use Windows PowerShell and a Visual Studio CMake generator. SQLite is included in the source tree.

~~~powershell
python -m pip install -r requirements-api.txt
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
Copy-Item build/Release/*.exe .
ollama pull nomic-embed-text
ollama pull qwen2.5:1.5b
python -m uvicorn api:app --host 127.0.0.1 --port 8000 --workers 1
~~~

With a single-configuration generator, configure with `-DCMAKE_BUILD_TYPE=Release` and copy the executables from `build/`. On Linux or macOS copy the compiled ingest_worker, embedding_worker and storage_demo executables to the project root. The optional larger model can be installed with `ollama pull qwen2.5:3b`.

Open [VectorBase](http://127.0.0.1:8000/) and upload [CS301.pdf](samples/CS301.pdf). Ask “How can I prevent circular wait?” and open the citation. Query settings let you switch to retrieval only. Chats stay in the current page session and each question is evaluated independently.

## Engineering highlights

- Compare exhaustive cosine search, KD-tree and a simplified HNSW graph in [C++](src/).
- Combine semantic retrieval and BM25 using reciprocal rank fusion. Inspect the [API](api.py) and [browser interface](frontend/).
- On 1,000 embedded Python docstrings, HNSW with efSearch 50 achieved 89% Recall@5 at 2.01× the median speed of an exhaustive scan. See the [measurements](results/lesson-08/summary.csv).
- Compare retrieval depth, prompting and model size in the [RAG experiments](LESSON-11.md). These are small local benchmarks. Quote validation verifies text provenance and cannot guarantee factual correctness.

This application is for a trusted single user on localhost. Uploaded libraries, build products, model weights and local credentials are excluded from version control. Historical lessons refer to pre-indexed demo databases and portable tools in the original workspace. A fresh checkout starts with an empty library. Use the commands above to build and populate it.

## Development notes

## [Lesson 12 · Local FastAPI service](LESSON-12.md)

[API routes](api.py) · [OpenAPI schema](results/lesson-12/openapi.json) · [Recorded example](results/lesson-12/example.json) · [Python demo](samples/api_demo.py)

Start Ollama with `.\serve-local.ps1` if stopped. Start the API in another PowerShell window with `.\serve-api.ps1`. Open [interactive docs](http://127.0.0.1:8000/docs). The sample API library in this workspace already contains CS301.pdf and notes.txt. Use one server worker and keep the service local.

## [Lesson 11 · RAG optimization and comparative benchmarking](LESSON-11.md)

[Compare tuning and new questions](results/lesson-11/index.html) · [Results](results/lesson-11/summary.csv) · [Runner](benchmarks/optimize.py)

~~~powershell
Invoke-Item results/lesson-11/index.html
~~~

The report works offline. The live CLI now accepts `-k`, `--prompt original|focused` and `--model qwen2.5:1.5b|qwen2.5:3b`. See the lesson for controlled comparisons.

## [Lesson 10 · End-to-end RAG evaluation](LESSON-10.md)

[Explore all 16 paired questions](results/lesson-10/index.html) · [Results](results/lesson-10/summary.csv) · [Benchmark runner](benchmarks/rag_eval.py)

~~~powershell
Invoke-Item results/lesson-10/index.html
~~~

## [Lesson 9 · Answers with citations](LESSON-09.md)

Start `.\serve-local.ps1` in a separate PowerShell window if needed. The local pipeline uses Nomic, C++ hybrid retrieval and Qwen2.5 1.5B. [Read the generation and citation code](ask.py).

~~~powershell
python ask.py samples/course8.sqlite "How can I prevent circular wait?"
~~~

## [Lesson 8 · Ollama embeddings and HNSW evaluation](LESSON-08.md)

[Explore the real benchmark](results/lesson-08/index.html) · [Compare target ranks](results/lesson-08/target_ranks.csv)

Start `.\serve-local.ps1` in a separate PowerShell window if the workspace server is stopped. Then try the pre-indexed library.

~~~powershell
python embeddings.py semantic samples/course8.sqlite "Why are two programs stuck waiting for each other?" -k 1
python embeddings.py hybrid samples/course8.sqlite "CS301 circular wait" -k 1
~~~

[Lesson 7: PDF and TXT ingestion](LESSON-07.md) · [C++ chunker](src/ingestion.cpp) · [Sample PDF](samples/CS301.pdf)

~~~powershell
python ingest.py --preview --words 8 --overlap 2 samples/notes.txt
$db = "lesson7-$([guid]::NewGuid().ToString('N')).sqlite"
python ingest.py --db $db samples/CS301.pdf samples/notes.txt
.\storage_demo.exe $db keyword "circular wait"
~~~

Imports support BM25 immediately. Run `python embeddings.py index $db` for vector search. The first text
import into a v1 library upgrades it to schema v2. Use a fresh file for this demo.

[Lesson 6: Hybrid search with RRF](LESSON-06.md) · [Fusion code](src/hybrid.cpp)

Run `.\storage_demo.exe --hybrid-demo` for a temporary four-passage example.
For a saved manual-2d library, run `.\storage_demo.exe $db hybrid "CS301 deadlock" 1 0 5`.
The last three arguments are the two manual query coordinates and final result limit.

[Lesson 5: Inverted index and BM25](LESSON-05.md) · [Keyword search code](src/bm25.cpp)

Run a keyword search on a seeded Lesson 4 database with
`.\storage_demo.exe $db keyword "deadlock"`. The optional final argument sets k.

[Lesson 4: Persistent storage with SQLite](LESSON-04.md) · [Schema](src/schema.sql) · [Library API](include/vectorbase/storage.hpp)

Run the storage demo in PowerShell with a new filename:

~~~powershell
$db = "practice-$([guid]::NewGuid().ToString('N')).sqlite"
.\storage_demo.exe $db seed
.\storage_demo.exe $db search 3 4
~~~

SQLite is compiled from [bundled source](third_party/sqlite/README.md). A standard build needs both C and C++17 compilers.

[Lesson 3: Performance benchmarking](LESSON-03.md) · [Open the interactive results](results/lesson-03/index.html)

[Lesson 2](LESSON-02.md) adds a simplified HNSW graph and a recall experiment. Lesson 1 implements exact nearest-neighbor search in C++17. This is a separate
implementation inspired by [Your-OWN-AI](https://github.com/perryvegehan/Your-OWN-AI).
The vectors are small enough to check by hand. They stand in for future document
embeddings. Nothing is sent over the network.

## Run the demo

In PowerShell, from this directory, predict the closest ID before running each command.

~~~powershell
.\vector_demo.exe 1
.\vector_demo.exe 4
~~~

The number is k, the maximum number of neighbors to return. Accepted values
are 1 to 20. A four-row library can return at most four hits. The program prints
each passage ID followed by its distance. Smaller distances rank first.

To rebuild and run the tests in this workspace, use **.\build-local.ps1**.
The script uses the portable LLVM-MinGW and Ninja tools in the sibling work
area. It restores PATH when it finishes. For a separate checkout, use a C++17
compiler and CMake 3.20 or newer with the standard commands below.

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release -V
~~~

## 1. How does a document become searchable?

Start with [the types](include/vectorbase/search.hpp). A Passage pairs a stable
ID with a list of numbers. Later a local model will produce these coordinates
from text. The search engine only needs the numbers. A Hit holds the ID and
distance, so returning a match does not copy its vector.

Read [the four example rows](src/main.cpp). Our query is [3, 4].

| ID | Vector | Euclidean | Manhattan | Cosine distance |
|---|---|---:|---:|---:|
| 1 | [6, 8] | 5 | 7 | 0 |
| 2 | [3, 5] | 1 | 1 | 0.00531 |
| 3 | [5, 4] | 2 | 2 | 0.03172 |
| 4 | [-3, -4] | 10 | 14 | 2 |

For ID 1 the coordinate differences are 3 and 4. The straight-line length is
sqrt(9 + 16) = 5. Walking along each axis costs 3 + 4 = 7. Dividing each vector
by its length gives [0.6, 0.8] twice, so their directions match exactly.
Cosine similarity is 1 and cosine distance is 1 minus that, or 0.
A zero vector has no direction, so the shared index rejects it.

## 2. Why keep a heap?

The distance helpers now live in [metrics.hpp](src/metrics.hpp). Find BestK and Search::scan in [search.cpp](src/search.cpp). For Euclidean
distance and k = 2, the scan sees 5, 1, 2, 10. Keep 5 and 1. Replace 5 with 2.
Discard 10. The max-heap puts the worst retained hit on top for quick comparison.
Popping gives worst first, so reverse the output. Lower IDs win ties.

For n passages of dimension d, the scan spends O(n*d) on distances and at most
O(n*log(k+1)) on heap work. It retains O(k) hits, plus O(d) for a normalized query.

## 3. When can a KD-tree skip work?

Search::Search partitions row offsets at the median and cycles through axes.
Read Search::kd_tree with k = 1 and Euclidean distance. The root is ID 3 at
x = 5. Search left first because the query has x = 3. ID 2 is only one unit
away. Every point to the right is at least two units away in x alone, so we
can skip ID 1. If the bound ties the current best distance, visit the branch
because it might contain a smaller ID.

For cosine, index unit vectors separately. For two unit vectors u and v,
squared Euclidean distance equals 2 - 2 times their dot product. That is why
the code uses half the squared coordinate gap as its cosine lower bound.
Building two trees costs memory. In high dimensions many branches may survive
pruning and the tree can visit every row. Measure before claiming a speedup.

## 4. How do we know the results are correct?

[The tests](tests/search_tests.cpp) check known distances, ties, invalid inputs
and empty or small collections. A separate ranking baseline sorts every row.
Both implementations must match its IDs and distances for 4 dimensions
(1, 2, 16, 768), 25 queries per dimension, 3 metrics and 3 choices of k.
That makes 900 configurations. The baseline shares the distance routine, so
the hand-calculated cases are important independent checks.

## Practice before moving on

- If ID 1 changes to [30, 40], which distance stays at zero? Explain why.
- Why would a min-heap make replacing the worst hit harder?
- If a graph finds four of five exact IDs, what is its Recall@5?

Answers: cosine distance, because scaling by a positive factor preserves
direction. A min-heap exposes the best hit, while eviction needs the worst.
The graph recovers 4/5, or 80 percent.
