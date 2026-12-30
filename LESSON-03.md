# Lesson 3. When is an index worth building?

Open the [interactive report](results/lesson-03/index.html) in a browser.
Keep the 5,000-row, 16-dimensional workload selected. Move the minimum recall
from 90% to 95%. Which method would you ship under each constraint?

## 1. Choose a reference before measuring speed

Start with the full scan. It scores every row and gives the exact five IDs for
a query. The KD-tree must agree with that ordering, including ID tie breaks.
HNSW can miss neighbors. Use the same query, rows, distance and k for every
method. Changing efSearch reuses the graph. Changing the metric rebuilds it.

The [runner](benchmarks/benchmark.cpp) draws integer coordinates from -100 to
100 using separate seeded streams for data and queries. For a given dimension
the 1,000-row collection is a prefix of the 5,000-row one. The program uses the
same 20 queries for both. A separate stream does not rule out coincidental
matches. Inputs are synthetic and contain no documents.

## 2. Decide what the clock measures

Read run() in the runner. Search construction validates rows, normalizes
vectors and builds two KD-trees. The first build column combines these costs.
The second measures the additional graph build. Both are single observations.

For a query the timed section is only:

~~~cpp
const auto before = Clock::now();
const auto hits = search(i);
const auto after = Clock::now();
~~~

std::chrono::steady_clock measures elapsed time without wall-clock changes.
The timed function includes query preparation and returning ordered hits.
Generating inputs, building indexes, checking recall, file writes and rendering
are outside the interval. No language model or network is involved.

Each query gets one warm-up per method. Then method order rotates across 11
trials to spread first-position effects. These are repeated warm requests from
one caller. They say little about cold starts, concurrent load or tail latency
for a large population of users.

## 3. Check a median by hand

Find query 1 at 5,000 rows, 16D, Euclidean, Scan in [trials.csv](results/lesson-03/trials.csv).
Sort the 11 times in microseconds.

~~~text
194.7  195.7  196.2  196.3  197.1  [197.2]  197.3  198.5  207.4  214.7  216.3
~~~

The sixth value is the query median. For a workload, pool all 220 calls for
one method. The nearest-rank P50 is the 110th sorted value, P95 the 209th.
These values describe this sample. They are not averages of per-query medians.
For the scan they are 200.2 and 266.4 microseconds. Divide by 1,000 for ms.

## 4. Recover recall directly from the IDs

For that same query, compare the [per-query rankings](results/lesson-03/queries.csv).

| Method | Ordered IDs | Hits |
|---|---|---:|
| Scan | 1381 3945 3116 1485 927 | 5/5 |
| HNSW-5 | 1107 2524 3933 1538 3400 | 0/5 |
| HNSW-15 | 1381 3945 3116 1485 586 | 4/5 |
| HNSW-50 | 1381 3945 3116 1485 586 | 4/5 |

The HNSW suffix is efSearch. Increasing it does not guarantee that each query
improves. Count the overlap once per query, even though timings repeat 11 times.
Across 20 queries, HNSW-50 recovered 92 of 100 exact neighbors. No relevance
labels were used. To evaluate real document usefulness we would also need
questions with human-judged relevant passages.

## 5. Weigh the trade-off

For 5,000 rows at 16D, scan P50 divided by HNSW-50 P50 gives
200.2 / 129.2 = 1.55 times the speed. The saved 71 microseconds per lookup
comes with eight missed neighbors in this sample. At a 95% recall threshold
neither HNSW-50 nor either narrower setting qualifies. Scan beats the KD-tree.

Graph construction took about 1,523 ms here. Dividing 1,523,000 microseconds
by 71 suggests roughly 21,450 repeated queries to offset that extra cost
at the observed median difference. This is a rough planning example, not a
measured break-even point. It assumes shared setup is already paid for, steady
costs, no rebuilds and an acceptable loss in recall.

For a dimensionality comparison hold n at 1,000 and use Euclidean distance.
The KD-tree is fast in 2D. In higher dimensions more branches may survive the
split-plane check, adding traversal cost. The timing data alone does not count
how many branches were pruned. A follow-up experiment could instrument visits.

## 6. Repeat and verify

From this folder in PowerShell, use a new folder name for each run.

~~~powershell
.\build-local.ps1
$run = "results/run-$(Get-Date -Format yyyyMMdd-HHmmss)"
.\vector_bench.exe $run
python benchmarks/report.py $run
Start-Process "$run/index.html"
~~~

The C++ executable writes all measurements. Python 3.9+ uses only the standard
library to cross-check IDs, trial counts, percentiles, order, recall and ratios
before writing the offline report. The viewer does not require Python.
Use the same Release build and avoid competing work when comparing runs.

- [Settings and hardware](results/lesson-03/config.txt)
- [Saved inputs](results/lesson-03/inputs.csv)
- [Preparation times](results/lesson-03/build.csv)
- [All 40 method comparisons](results/lesson-03/summary.csv)
- [Calculation helpers](benchmarks/stats.hpp) and [unit tests](tests/benchmark_tests.cpp)

Interview drill: explain why a method with a 16.46x speedup would be a poor
default on the 5,000-row 128D dataset. Check its recall in the report before
answering. Then explain why returning fewer correct IDs can still look fast.
