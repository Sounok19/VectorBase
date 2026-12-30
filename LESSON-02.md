# Lesson 2. How HNSW can miss a neighbor

HNSW stands for Hierarchical Navigable Small World. The graph is an index
over the same passages we searched in [Lesson 1](README.md). Each node holds
links to other rows. The original vectors stay in one Search object.

## 1. Build a small graph

Run this in PowerShell from the VectorBase directory.

~~~powershell
.\vector_demo.exe 2 2
~~~

Each row starts on layer 0. A seeded random draw gives each row roughly a
1/M chance of another layer, repeatedly. Starting at the highest entry, find
nearby old rows and offer links in both directions on each shared layer.
Trim each list separately when it exceeds M, so reverse links can disappear.

The tiny demo uses M = 3. All four points fit on a fully connected base.
The six edges below include both diagonals.

~~~text
  1 -------- 2
  | \      / |
  |   \  /   |
  |   /  \   |
  | /      \ |
  3 -------- 4
~~~

The numbers are passage IDs, not coordinates. Follow the Euclidean trace
for [3,4]. On the upper layer ID 1 is expanded first. On layer 0, expanding
ID 1 exposes ID 2 at distance 1, ID 3 at 2 and ID 4 at 10. ID 1 itself is
5 units away. Keep IDs 2 and 3. The base expansion order is 1, 2, 3.
The demo evaluates six distances across both layers. A full scan needs four.
Small collections can favor brute force.

## 2. Follow the two heaps

Read explore in [hnsw.cpp](src/hnsw.cpp). This one function supports both
insertion and search.

- todo is a min-heap. Explore the nearest promising node next.
- best is a max-heap. Remove the worst retained candidate when a closer one arrives.
- seen prevents duplicate evaluations within a layer. A node can be checked again
  on a different layer. An expansion means inspecting its neighbors.

On upper layers, keep one lead. On layer 0, keep up to efSearch candidates
in best. Stop when the nearest remaining lead is farther than the worst
candidate in a full best heap, or the frontier empties. Return the first k.
The stopping rule is a heuristic. A farther node could lead to an excellent hit.
The KD-tree uses a proven lower bound instead.

## 3. Change one setting

~~~powershell
.\vector_demo.exe 5 5 --lab
.\vector_demo.exe 5 15 --lab
.\vector_demo.exe 5 50 --lab
~~~

Keep k at 5. The second number controls efSearch. It limits retained candidates,
not visits. Every run repeats 30 queries on 200 synthetic eight-dimensional
vectors with Euclidean distance and seed 42. M = 12 caps outgoing links per
layer. efConstruction = 100 controls the candidate pool during insertion.
Changing either build parameter requires rebuilding. Changing efSearch does not.

| efSearch | Exact IDs recovered | Recall@5 | Mean distance evaluations |
|---:|---:|---:|---:|
| 5 | 139/150 | 92.67% | 63.07 |
| 15 | 147/150 | 98.00% | 102.00 |
| 50 | 150/150 | 100.00% | 177.33 |

First query at width 5, in expansion order within each layer:

~~~text
Layer 2      31
Layer 1      31   85
Layer 0      85  108  168   30  190

Exact IDs   168  108   30  190  106
HNSW IDs    168  108   30  190   85
~~~

Four shared IDs give 80% recall on this query. At width 50 the search also
discovers 106, which replaces 85. Recall measures agreement with exact neighbors.
The table measures work and agreement on this fixture. It cannot establish
a general latency improvement or relevance on real documents.

## 4. What makes this implementation a teaching variant?

The graph keeps adjacent insertion rows connected on layer 0. This simple
connectivity safeguard costs up to two of the M edge slots. It can favor
unrelated rows. Other edges favor nearby vectors without a diversity heuristic.
Only one metric-specific graph is active at a time. Call build_hnsw again when
the metric changes. The current index is static and uses in-memory data.

## 5. Test yourself

- Why do we keep 50 candidates if the user only wants five?
- Why can a graph search return a valid distance but the wrong fifth neighbor?
- Which parameters require rebuilding, and which can change per query?

Practice explaining the first query aloud. Then inspect
[the tests](tests/hnsw_tests.cpp). They verify the full-width results against
brute force and check that narrow results are unique, sorted and correctly
scored. A full-width search here can visit the entire connected base.

Rebuild with .\build-local.ps1. [Lesson 3](LESSON-03.md) measures query latency separately from construction time. Storage, ingestion, hybrid search, the UI and RAG remain planned.

