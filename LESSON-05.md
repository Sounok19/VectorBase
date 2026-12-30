# Lesson 5. Why does adding CS301 change the ranking?

VectorBase now supports keyword search over saved passage text. Read
[the BM25 implementation](src/bm25.cpp) alongside this example.
The vector engine and keyword engine use the same passage IDs. Their scores
have different meanings. A smaller distance is closer, while a larger BM25
score indicates a stronger lexical match for this query.

## 1. Reproduce the experiment

In PowerShell, from the VectorBase directory, start with an empty practice file.
The coordinates are placeholders required by the existing import API. Keyword
scoring ignores them. Each command opens a new process.

~~~powershell
$db = "keywords-$([guid]::NewGuid().ToString('N')).sqlite"
.\storage_demo.exe $db add exam.txt 3 5 "CS301 deadlock prevention notes"
.\storage_demo.exe $db add revision.txt 6 8 "Deadlock detection deadlock recovery"
.\storage_demo.exe $db add networks.txt 5 4 "CS302 network routing notes"

.\storage_demo.exe $db keyword "deadlock"
.\storage_demo.exe $db keyword "CS301 deadlock"
.\storage_demo.exe $db keyword "CS301 deadlock" 1
~~~

The last argument limits results to the best k passages. The default is 5
and the valid range is 1 to 20. Try the same command with an existing Lesson 4
file and a term from one of your saved passages.

## 2. Build the inverted index

Read BM25::tokenize and BM25::add. Lowercase ASCII letters and split on
non-alphanumeric characters. Preserve numbers inside terms. CS301 survives
as cs301. CS-301 becomes two terms. No stemming, phrase matching, stop-word
filtering or translation is applied. Use the same tokenizer at query time.

Each posting stores a passage ID and a frequency. The word deadlock occurs
twice in passage 2, but contributes only one posting for that passage.

| Term | Postings (passage ID, frequency) |
|---|---|
| cs301 | (1, 1) |
| deadlock | (1, 1), (2, 2) |
| notes | (1, 1), (3, 1) |
| network | (3, 1) |

A hash map associates each term with a vector of postings. A second map
stores passage lengths. For CS301 deadlock, read three postings and accumulate
scores for two distinct IDs. A passage matching either term is eligible.
Repeated query terms count once. No matches produce an empty list.

## 3. Calculate the scores by hand

N counts passages. tf is the number of occurrences of a term in one passage.
df counts passages containing the term. L is the passage length in tokens.
A is the average passage length. The constants k1 = 1.2 and b = 0.75 control
frequency saturation and length normalization.

~~~text
IDF = ln(1 + (N - df + 0.5) / (df + 0.5))
term points = IDF * 2.2 * tf / (tf + 1.2 * (0.25 + 0.75 * L/A))
score = sum of points from distinct matching query terms
~~~

In this example N = 3 and L = A = 4. The frequency multiplier reduces to
2.2 * tf / (tf + 1.2). One occurrence has weight 1, two have weight 1.375.
A second occurrence helps, with a smaller benefit than the first.

| Passage | cs301 points | deadlock points | Total for both terms |
|---|---:|---:|---:|
| 1 | 0.9808 | 0.4700 | 1.4508 |
| 2 | 0 | 0.6463 | 0.6463 |
| 3 | 0 | 0 | Excluded |

For deadlock alone, passage 2 wins. Adding the rarer course code reverses
the ranking. If two passages have equal scores, the smaller passage ID wins.
A BM25 score is unbounded across collections and is not a probability.

## 4. Delete a document and predict the result

Use only the new practice database from step 1.

~~~powershell
.\storage_demo.exe $db delete 1 --yes
.\storage_demo.exe $db keyword "CS301"
.\storage_demo.exe $db keyword "CS301 deadlock"
~~~

The first search is empty. Passage 2 still matches the second query through
deadlock. Its text did not change, but N is now 2 and df is 1. The score
becomes ln(2) times 1.375, approximately 0.9531. Corpus statistics matter.

## 5. Explain the engineering trade-off

[Library::Impl::rebuild](src/storage.cpp) reads the stored text and embeddings.
It stages both keyword and vector indexes together before publishing a write.
Failed imports keep the old indexes. The database schema is unchanged.
Opening a library rebuilds everything, including the graph. The keyword
lookup itself requires no query embedding or Ollama. Startup still requires
valid stored vectors and rebuilding the collection can be expensive.

For P matching postings and C distinct candidate passages, accumulation
takes expected O(P) hash-map work. Partial sorting takes O(C log(k+1)) for
the top k, after tokenizing and sorting query terms. Frequent terms can still
touch most passages. The CLI requests a per-term trace for teaching. Call
Library::keyword without the optional trace to avoid storing the breakdown.

[Tests](tests/bm25_tests.cpp) check ranking, numeric scores, repeated words,
length normalization, ties, bounds and rollback. The [process test](tests/restart.cmake)
checks that keywords survive reopening and disappear after deletion.
Run .\build-local.ps1 to rebuild and test.

Interview prompt: What happens when a user asks for "processes waiting on
one another" but the source says only "deadlock"? If the texts share no
tokens, BM25 misses the passage. Semantic retrieval may find it. The next
lesson will combine the two ranked lists using reciprocal rank fusion.
