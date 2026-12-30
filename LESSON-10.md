# Lesson 10 · Evaluate the complete RAG pipeline

[Explore the paired results](results/lesson-10/index.html) · [Summary](results/lesson-10/summary.csv) · [Every score](results/lesson-10/scores.csv) · [Raw model responses](results/lesson-10/runs.jsonl)

**The main finding** — In 23 of 24 answerable trials the right document reached Qwen. Only 14 answers were published, and four of those added irrelevant information. A search benchmark alone would have missed both problems.

## 1. Start with a question you can grade

Imagine borrowing a laptop. The library notice says "The library lends laptops for 14 days." A tablet has a seven-day limit. A question about laptop loans should produce 14 days and cite the laptop notice. A question about the daily projector fee has no answer anywhere in the library.

The [test set](benchmarks/campus.json) contains 20 short fictional campus notices, 12 questions with one reference file and expected phrase each, and four questions with missing information. We chose similar room numbers, printer error codes, loan periods and shuttle times to make irrelevant matches easy to spot. Only the notices go into SQLite. The answer key stays outside the prompt.

## 2. Make the comparison fair

The [runner](benchmarks/rag_eval.py) imports the notices as separate TXT files using Lesson 7 and indexes them with Nomic. It calls the same [pipeline](ask.py) as the CLI. We added a semantic option to the [C++ worker](src/embedding_worker.cpp) so both modes pass the same type of source records to the model.

* Semantic uses HNSW on the embedded question.
* Hybrid combines HNSW and BM25 with reciprocal rank fusion.
* Both request three passages. We keep the prompt, citation checks, Qwen2.5 1.5B, temperature 0 and seed 42 fixed.
* Each mode gets an untimed warm-up with a separate question. We alternate which mode runs first and make a fresh query embedding and generation call for every measured trial.
* There are 16 unique questions and 32 timed trials. These are paired observations. Each mode sees each question once. Index setup took 3.18 seconds separately.

## 3. Understand the scoreboard

| Check | Semantic | Hybrid |
|---|---:|---:|
| Reference document ranked first | 12/12 | 9/12 |
| Reference document in top three | 12/12 | 11/12 |
| Published response contained expected answer | 6/12 | 8/12 |
| Verified quotation and source metadata | 8/8 | 10/10 |
| Relevant individual citations | 6/8 | 8/10 |
| Expected answer and all citations relevant | 4/12 | 6/12 |
| Unsupported questions withheld | 4/4 | 4/4 |
| Strict end-to-end success | 8/16 | 10/16 |

**Retrieval.** Hit@3 asks whether the expected file is anywhere among the first three. There is one target per question. Lesson 8 measured agreement with exhaustive vector search. Here we measure agreement with a human-written answer key. A method can match brute force perfectly and still return the wrong text.

**Answer correctness.** The [offline scorer](benchmarks/rag_report.py) checks the answer before the Sources section. It looks for the expected phrase using case-insensitive token boundaries and accepts singular or plural weekday names. This prevents "14 days" from matching "4 days". A refusal scores zero on an answerable question. A paraphrase can fail and a negated phrase can pass. Inspect the original answers before using these counts to make a product decision.

**Citation correctness.** The scorer checks the citation markers, supplied file, single-line source location, passage ID and exact quote against the benchmark notices. It stops on broken provenance. For relevance, a citation must also point to the expected notice and quote the expected phrase. All 18 quotations were genuine. Four supported facts unrelated to the question. This rule is specific to these single-source questions.

**Unsupported rejection.** A missing-evidence response or a validation block counts as withheld. The summary separates the two. Qwen set supported=false in all eight unsupported trials. It also did so ten times on answerable trials, nine with the right document in the supplied context. Always refusing would score 4/4 here and 0/12 on the answer test.

**Overall success.** For answerable questions, require a matching answer and every citation to be relevant. For unsupported questions, require withholding. Hybrid passed six answerable and four unsupported cases. That gives (6 + 4) / 16 = 62.5%. Semantic passed (4 + 4) / 16 = 50%. These are strict policy scores. Changing the proportion of unsupported questions changes the combined score.

## 4. Inspect three failures

Open the dashboard and choose the question number. Expand the ranked files to see the actual evidence.

* **4 — Laptop late fee.** Semantic ranked A04 first. Qwen generated the six-credit fee in its raw draft while marking the response unsupported. The application respected that flag. Hybrid retrieved only loan durations and missed A04. Two different failures produced the same user-facing refusal.
* **9 — Printer error PX710.** Both modes ranked A14 first. The other two documents appeared in a different order. Semantic withheld the answer. Hybrid answered "Close the rear panel." This shows sensitivity to the supplied context. One pair cannot establish why the decision changed.
* **11 — Astronomy club.** Both answers correctly said Thursdays and then mentioned photography on Mondays. Both quotations were real. Only the astronomy citation helped. Each response passed the answer check and failed the strict check.

## 5. Measure response time

| Seconds | Semantic | Hybrid |
|---|---:|---:|
| Median embedding and retrieval | 0.43 | 0.46 |
| Median generation and validation | 2.81 | 2.26 |
| Median total | 3.23 | 2.73 |
| p95 total | 6.26 | 5.07 |

The timer starts after the model availability check and ends after citation validation. It includes loading the SQLite library, starting the C++ worker, rebuilding indexes, embedding the query, retrieval and generation. It excludes Python startup, corpus indexing, warm-up and report writing. Medians are computed independently. With 16 samples, nearest-rank p95 is the maximum. Generation time depends on output length, caching and system load. Hybrid had a lower observed total median even though its retrieval stage had a slightly higher median.

## 6. Run it yourself

From VectorBase, view the report or rebuild it offline without Ollama.

~~~powershell
python benchmarks/rag_report.py results/lesson-10
Invoke-Item results/lesson-10/index.html
~~~

For live questions start `.\serve-local.ps1` in another window if needed. Lesson 9 covers the local models. Use the rebuilt worker from this workspace or run `.\build-local.ps1`.

~~~powershell
$db = "results/lesson-10/campus.sqlite"
$q = "What is the daily late fee for a laptop?"
python ask.py $db $q --mode semantic
python ask.py $db $q --mode hybrid
~~~

Run the entire experiment in a fresh directory to preserve the measured run.

~~~powershell
$out = "results/rag-$([guid]::NewGuid().ToString('N'))"
python benchmarks/rag_eval.py $out
Invoke-Item "$out/index.html"
~~~

The runner saves fixture.json with the corpus, model digests and environment. Each line of runs.jsonl contains one question, ordered retrieval, supplied filenames, parsed model payload when available, final output and stage timings. Raw drafts can contain rejected information. Only the final result is user-facing. Run `python tests/rag_eval_tests.py` to test the scoring logic offline.

## 7. Interview takeaway

“I compared semantic and hybrid retrieval with a paired evaluation. Semantic search retrieved every reference document, but the model still withheld half the answerable responses. I logged retrieval, the model's support decision and the final citations separately. That let me distinguish missing context, unnecessary refusals and genuine quotes that answered a different question.”

This is a small diagnostic benchmark with short fictional documents, one generator and one run per question per mode. Hybrid gained two strict passes. A larger held-out set with repeated runs and human review is needed before choosing a winner. My next experiment would compare one passage with three while keeping retrieval mode fixed, using new questions to check whether fewer distractors reduce refusals without losing needed evidence.
