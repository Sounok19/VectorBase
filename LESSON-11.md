# Lesson 11 · Can we improve RAG without making more mistakes?

[Explore the experiment](results/lesson-11/index.html) · [Compare scores](results/lesson-11/summary.csv) · [Read individual answers](results/lesson-11/scores.csv) · [Inspect the plan](results/lesson-11/plan.json)

Lesson 10 exposed unnecessary refusals and irrelevant extra facts. We can change the number of passages, the instruction to the model or the model itself. If we change all three at once, we cannot tell which change helped.

## 1. Make a controlled comparison

The [runner](benchmarks/optimize.py) copies the indexed Lesson 10 campus library and reruns the baseline. Each alternative differs from that baseline in exactly one column.

| Configuration | Retrieved passages | Prompt | Qwen2.5 |
|---|---:|---|---|
| Baseline | 3 | Original | 1.5B |
| One passage | 1 | Original | 1.5B |
| Five passages | 5 | Original | 1.5B |
| Focused prompt | 3 | Focused | 1.5B |
| Larger model | 3 | Original | 3B |

All five use Nomic embeddings, C++ hybrid search, reciprocal rank fusion, the same response schema, temperature 0, seed 42, six CPU threads and the same citation checks. Each timed call goes through [ask.py](ask.py). The scorer checks that configurations with equal k received identical passages in the same order. No answers from Lesson 10 were reused.

**Passage count.** With one passage the model has fewer distractions. If the first match is wrong, the model cannot recover the right answer from another document. Five passages give it more opportunities to find evidence and more ways to confuse similar policies. Here k controls the passages passed to generation. HNSW's efSearch controls how widely it searches the graph.

**Prompt wording.** The original prompt allows two facts. The focused version asks for the exact entity and attribute, one matching passage, one short quote and one answer with units. For example, a question about a fee needs a price. A loan duration about the same item answers a different question. The prompt is designed for single-fact lookup. It may omit useful information in multi-part questions.

**Model size.** We keep the prompt and retrieved evidence fixed and change from 1.5 billion to 3 billion parameters. A larger generator can still fail when the right passage is missing. Compare the measured quality gain with the extra waiting time.

## 2. Separate tuning from confirmation

We run all five configurations on the 16 Lesson 10 questions. This gives 80 tuning trials. There are 12 questions with known answers and four questions the library cannot answer.

The selection rule was set before examining results. Among the four alternatives, prefer the one that withholds the most unsupported answers. Break ties by the number of fully correct cited answers, then lower median total time. The baseline is the control and stays out of the challenger selection. Even if every alternative loses during tuning, we still confirm the strongest challenger against baseline.

The program records [the choice](results/lesson-11/selected.json) before calling the model for the [12 new questions](benchmarks/holdout.json). These use eight different target notices and four new missing-information questions. We run the baseline and challenger once per new question. That adds 24 confirmation trials. The questions are new, but the 20 fictional notices are shared. This tests performance on new questions within the same library.

## 3. Read the scores

* **Hit@k** counts answerable questions where the expected file appeared. Comparing k values changes the number of chances to find it.
* **Answer match** requires the expected phrase in the published response. A refusal cannot pass an answerable question.
* **Cited answer** also requires every quote to point to the reference notice and contain the expected phrase. A genuine quote about another item fails.
* **Withheld** counts unsupported questions where the application abstained or blocked an invalid result. Inspect the abstained and blocked columns separately.
* **Strict passes** add cited answers and correctly withheld unsupported questions. Each question gets one vote. Also compare wrong publications with refusals. This score gives both kinds of error zero credit, even when a wrong answer could be more costly.
* **Time** covers fresh embedding, worker startup, SQLite loading, retrieval, generation and checks. It excludes the initial model inventory check, document indexing and warm-ups. Stage medians need not add up to total median.

We use the [Lesson 10 scorer](benchmarks/rag_report.py) for consistent phrase and quote checks. Phrases are a proxy. A valid paraphrase can fail, while a sentence containing the right words with the wrong meaning can pass. Review the underlying answers before drawing conclusions.

## 4. Tuning results

Each row includes 12 answerable and four unsupported questions. The final score adds the two columns immediately before it.

| Change | Hit@k | Answer match | Cited answer | Withheld | Strict passes | Median |
|---|---:|---:|---:|---:|---:|---:|
| Baseline | 11/12 | 7/12 | 6/12 | 4/4 | 10/16 | 2.89 s |
| One passage | 9/12 | 8/12 | 8/12 | 4/4 | 12/16 | 2.11 s |
| Five passages | 12/12 | 6/12 | 6/12 | 4/4 | 10/16 | 2.88 s |
| Focused prompt | 11/12 | 11/12 | 11/12 | 2/4 | 13/16 | 3.98 s |
| Qwen2.5 3B | 11/12 | 0/12 | 0/12 | 4/4 | 4/16 | 3.37 s |

**Why one passage advanced.** It kept all four correct rejections while improving the strict answerable score from six to eight. The focused prompt won on total passes. It lost on the first selection criterion by giving a camera fee for a projector and a shuttle interval for a ticket price. It also answered a laptop fee question with a borrowing duration. This is a real trade-off between answering more questions and making unsupported claims.

**Why retrieving more can fail.** On question 4, A04 was fourth. With k=5 the correct six-credit fee reached Qwen, which still withheld the response. On question 1 the one-passage setting gave a genuine quote about tablets, claiming seven days for a laptop. Three passages let the model see the correct 14-day policy. Less context can remove distractions, but it makes a bad first match harder to recover from.

**Why rerun the control.** Lesson 10 reported eight answer matches for hybrid. This baseline run had seven, although both earned ten strict passes. Temperature zero and a fixed seed did not guarantee identical end-to-end results across the two runs. The tables compare the fresh control with alternatives from this experiment.

**Why a larger model did not win.** With the original prompt and JSON format, Qwen2.5 3B marked even answerable questions unsupported. Inspect the payload field in the tuning log. This is evidence about the tested setup. It does not establish that the larger model is worse across tasks.

After scoring, a [separate diagnostic](results/lesson-11/diagnostic.json) passed one sentence directly to the 3B generator. Given "The locker is purple.", both prompts correctly answered the color question and cited the supplied text. That confirms the model could produce a valid response through this interface. The two diagnostic calls are excluded from the 104 timed trials.

## 5. Did the improvement carry over?

| Check on new questions | Baseline, k=3 | Challenger, k=1 |
|---|---:|---:|
| Target ranked first | 8/8 | 8/8 |
| Answer matched with only relevant citations | 5/8 | 8/8 |
| Unsupported answers withheld | 3/4 | 3/4 |
| Strict passes | 8/12 (66.7%) | 11/12 (91.7%) |
| Median total | 3.50 s | 2.84 s |
| Slowest trial | 5.22 s | 3.64 s |

**Three gains, zero regressions, nine unchanged.** Question 4 asked where orientation starts. Both searches ranked A12 first. When shown three notices the model chose B214, the lost property office. With only A12 it answered B124. Questions 6 and 7 also improved, replacing refusals with the correct printer fix and photography club venue. Total median latency fell by about 19% using the unrounded values.

**The remaining failure matters.** Question 10 asked when the last afternoon shuttle leaves. Both configurations quoted its 25-minute frequency. That does not say when the last shuttle leaves. The quote was real, but it supported a different claim. Neither configuration improved rejection here.

**Recommendation.** Try `-k 1` for single-fact lookups when the top result is reliable. Keep the general CLI default at three. On the new set every reference notice happened to rank first. On the tuning set this happened only nine times out of twelve. This small study cannot predict performance on long documents or questions requiring multiple sources.

## 6. Run the experiments

From the VectorBase directory you can open the existing dashboard or regenerate it from saved traces without Ollama. The report checks trial completeness, source IDs, exact quotations, mode, prompt and model labels, equal-k contexts and the recorded choice of challenger.

~~~powershell
Invoke-Item results/lesson-11/index.html
python benchmarks/optimize_report.py results/lesson-11
~~~

For live runs, start `.\serve-local.ps1` in a separate PowerShell window if the local service is stopped. The portable workspace server already has the three models. On a different local Ollama installation, pull nomic-embed-text, qwen2.5:1.5b and qwen2.5:3b. Check that the embedding digest matches the Lesson 10 database. Recreate the Lesson 10 library if the embedding version changes.

**Change one setting at a time.** Try the same question with the baseline, a narrower context, a wider context, the focused prompt and the larger model.

~~~powershell
$db = "results/lesson-11/campus.sqlite"
$q = "How many days can I borrow a laptop?"
python ask.py $db $q
python ask.py $db $q -k 1
python ask.py $db $q -k 5
python ask.py $db $q --prompt focused
python ask.py $db $q --model qwen2.5:3b
~~~

**Repeat the full comparison.** Choose a fresh folder. Keep the original results available for comparison.

~~~powershell
$out = "results/opt-$([guid]::NewGuid().ToString('N'))"
python benchmarks/optimize.py $out
Invoke-Item "$out/index.html"
~~~

Use `python benchmarks/optimize.py $out --resume` after an interruption. The runner skips completed trials, checks prompt settings and model digests and warms up again. The [model record](results/lesson-11/models.json), [tuning log](results/lesson-11/tune.jsonl) and [confirmation log](results/lesson-11/holdout.jsonl) contain the exact run details. Raw model drafts can include rejected claims. The result field is what the user actually saw.

The smaller-model configurations rotate which runs first on each question. The 3B model runs as a separate block. The baseline and challenger alternate on the new questions. There is one warm-up per configuration per phase and one measured call per configuration per question. The 3B download overlapped the initial smaller-model block. Caching, machine load, model size, run order and answer length can all affect timings. Nearest-rank p95 is the slowest trial in each group of 12 or 16. Use these latencies as local observations.


## 7. Interview answer

“I changed one factor at a time and selected a challenger before testing it on new questions. Reducing context from three passages to one improved strict success from 8 to 11 out of 12 and reduced median latency by 19%. Every target ranked first on that set, so the improvement came from how the model used the context. On other questions the first passage was sometimes wrong. I kept retrieval depth configurable and documented both cases.”
