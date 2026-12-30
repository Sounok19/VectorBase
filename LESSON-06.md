# Lesson 6. How can second place win?

From PowerShell in VectorBase, run the temporary example. It uses in-memory
SQLite and leaves your saved libraries untouched.

~~~powershell
.\storage_demo.exe --hybrid-demo
~~~

The text query is **CS301 deadlock**. Its manually chosen vector is [1, 0].
These coordinates illustrate a disagreement. They do not measure the meaning
of these sentences. Real query embeddings come later.

## 1. Retrieve two lists

| ID | Text | Manual vector | BM25 rank | Cosine HNSW rank |
|---:|---|---|---:|---:|
| 1 | CS301 deadlock exam questions | [0, 1] | 1 | 4 |
| 2 | Deadlock prevention and avoidance | [4, 1] | 2 | 2 |
| 3 | Processes waiting for resources | [1, 0] | absent | 1 |
| 4 | Paging and memory management | [1, 1] | absent | 3 |

The keyword engine favors 1 because both words occur there. It skips 3 and
4 because neither term occurs. The graph puts 3 first because its vector
points in the query direction. The graph sees only numbers.

## 2. Convert each rank into points

A larger BM25 score is better. A smaller cosine distance is better. Adding
them directly would mix units and directions. Instead each ranked list gives
a passage 1 / (60 + rank) points. Start at rank 1. An absent passage adds zero.

| ID | Calculation | RRF score | Final position |
|---:|---|---:|---:|
| 2 | 1/62 + 1/62 | 0.03225806 | 1 |
| 1 | 1/61 + 1/64 | 0.03201844 | 2 |
| 3 | 0 + 1/61 | 0.01639344 | 3 |
| 4 | 0 + 1/63 | 0.01587302 | 4 |

With the offset 60, the difference between first and second is small.
Appearing twice can dominate a single high placement. This is especially
strong here because each list contributes at most 20 candidates. Even two
20th-place votes (2/80) beat a single first-place vote (1/61). A smaller
offset would give top ranks more influence. RRF ignores raw score margins.

That also explains a limitation. The winner omits CS301. If a course code
must be present, use a hard filter in a future version. A ranking preference
cannot enforce such a requirement. Scores are neither probabilities nor
evidence that an answer is supported.

## 3. Follow the implementation

1. [Library::hybrid](src/storage.cpp) requests up to 20 results from each
   engine, even for a final k of 1. Otherwise ID 2 would be dropped before
   fusion. The library must use cosine for the graph. HNSW uses efSearch 50.
2. [fuse_rrf](src/hybrid.cpp) uses an unordered_map keyed by passage ID.
   It counts one vote per distinct passage per list. An internal rank of 0
   means absent and never earns points. Two passages from the same file
   remain separate because they can cite different pages.
3. Sort by descending sum, breaking ties by smaller ID, then retain k
   results. k is an integer from 1 through 20. [HybridResult](include/vectorbase/hybrid.hpp)
   keeps both input lists and both ranks for explanation.
4. [The CLI](src/storage_demo.cpp) fetches source text and locations by ID.
   The vector query must match the saved model and dimensions. If no tokens
   match, the fused order follows HNSW. If the query vector is unavailable,
   use the separate keyword command. No model runs in this lesson.

For L inspected list entries and U unique candidates, expected fusion cost
is O(L + U log U) time and O(U) extra space. U is at most 40 here. The cost
of the two searches and loading the library is separate.

## 4. Change one variable

Create a fresh practice database. The sample records use the existing
manual-2d model and each command reopens SQLite.

~~~powershell
$db = "rrf-$([guid]::NewGuid().ToString('N')).sqlite"
.\storage_demo.exe $db add exam.txt 0 1 "CS301 deadlock exam questions"
.\storage_demo.exe $db add notes.txt 4 1 "Deadlock prevention and avoidance"
.\storage_demo.exe $db add processes.txt 1 0 "Processes waiting for resources"
.\storage_demo.exe $db add memory.txt 1 1 "Paging and memory management"
.\storage_demo.exe $db hybrid "CS301 deadlock" 1 0 1
.\storage_demo.exe $db hybrid "CS301 deadlock" 0 1 1
.\storage_demo.exe $db hybrid "missing" 1 0 2
~~~

In the first two commands the final 1 means return just the winner. Changing
the query vector from [1,0] to [0,1] makes ID 1 first in both lists.
It wins with 2/61 = 0.03278689. In the last command BM25 has no matches,
but vector IDs 3 and 2 still appear. Retrieval can return irrelevant neighbors.

## 5. Prepare for the interview

Run .\build-local.ps1 to rebuild and test. The [fusion tests](tests/hybrid_tests.cpp)
cover the original design example, ties, duplicates, source-only hits, top-k,
model compatibility and deletion. The [restart test](tests/restart.cmake)
checks a saved query after reopening and deleting a document.

Practice explaining why the top result changes, why top-k is applied last and
why a high RRF score cannot establish relevance. For a real evaluation, label
the relevant passage IDs for questions with exact codes and paraphrases.
Compare BM25, vector and hybrid results on the same questions. Exact nearest
neighbors alone cannot tell us which passages answer a question.
