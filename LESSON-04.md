# Lesson 4. What survives a restart?

VectorBase now stores document metadata, passage text, source locations and
vectors in a SQLite file. The nearest-neighbor algorithms still run in C++.
The example uses hand-written passages and coordinates. The filenames represent
sample records. No PDFs are read and no embedding model runs in this lesson.

## 1. Run the experiment

Open PowerShell in the VectorBase folder. Each line starting with the executable
launches a completely new process. A new filename keeps previous runs intact.

~~~powershell
$db = "practice-$([guid]::NewGuid().ToString('N')).sqlite"
.\storage_demo.exe $db seed
.\storage_demo.exe $db list
.\storage_demo.exe $db show 2
.\storage_demo.exe $db search 3 4
~~~

The PowerShell variable holds only a path. Copy the filename printed by
Write-Output $db if you plan to close PowerShell and return later.
Opening an existing library never seeds it automatically.

| Passage ID | Document ID | Location | Manual vector | Distance to [3,4] |
|---:|---:|---|---|---:|
| 1 | 1 | OS.pdf page 1 | [6,8] | 5 |
| 2 | 1 | OS.pdf page 2 | [3,5] | 1 |
| 3 | 2 | Networks.txt line 1 | [5,4] | 2 |
| 4 | 2 | Networks.txt line 2 | [-3,-4] | 10 |

Expect IDs 2, 3, 1, 4 from all three algorithms. The CLI uses Euclidean
distance. The C++ Library constructor also accepts cosine or Manhattan.

## 2. Identify the relationships

Read [the actual schema](src/schema.sql) before looking at the C++ wrapper.

~~~text
library (single model configuration per file)
    model + revision + dimensions

documents                           passages
    id 1   OS.pdf  ----------------- id 1   document_id 1   page 1
                       +------------ id 2   document_id 1   page 2
    id 2   Networks.txt ------------ id 3   document_id 2   line 1
                       +------------ id 4   document_id 2   line 2
~~~

A primary key identifies a row. A foreign key points to an existing parent.
One document owns many passages. A passage ID is stable across restarts.
The ordinal counts from 1 inside each document. UNIQUE(document_id, ordinal)
prevents two passages from occupying the same position in that document.
Two documents can have the same filename. A search hit holds the passage ID,
so the program can find the matching text and citation after ranking.

The first successful import pins the embedding model, revision and dimensions
to the file. Even after deleting every document, use a new file to switch models.
Two models may produce vectors of the same size with unrelated meanings.

## 3. Follow an insert

Start at Library::insert in [storage.cpp](src/storage.cpp). The demo uses the
same function to save a complete sample document or a one-line note.

1. BEGIN IMMEDIATE starts a write transaction.
2. Check the model or set it for the first import. Insert the parent with
   bound parameters. The returned row ID becomes each child's document_id.
3. Check each location and vector. Serialize each coordinate into four
   little-endian bytes. Store the resulting byte sequence as a BLOB.
4. Read the pending rows on this connection, in ascending passage ID order.
   Build a candidate Search object with its KD-trees and HNSW links.
5. COMMIT, then swap the candidate into use. If a step before commit throws,
   the transaction object's destructor rolls back the pending rows. The old
   index remains in place. This lifetime-based cleanup is called RAII.

## 4. Understand the bytes

The two floats [3,5] are stored as the eight bytes 00 00 40 40 00 00 A0 40.
A 768-dimensional float32 vector occupies 3,072 bytes of payload. SQLite also
stores row and page metadata. The application reconstructs the floats when
loading the file and rejects invalid widths, nonfinite values and zero vectors.

Optional read-only check in a SQLite viewer:

~~~sql
SELECT d.filename, p.id, p.ordinal, length(p.embedding) AS bytes,
       hex(p.embedding) AS stored_hex
FROM documents AS d JOIN passages AS p ON p.document_id = d.id
ORDER BY p.id;
~~~

SQLite uses relational indexes for keys. The C++ KD-trees and HNSW graph
serve a different purpose. They rank nearby vectors. Recreating them from
stored bytes avoids rerunning an embedding model or storing graph pointers.

## 5. Delete and reopen

Use only the disposable practice file from step 1. The command expects a
document ID. The --yes flag confirms the deletion.

~~~powershell
.\storage_demo.exe $db delete 1 --yes
.\storage_demo.exe $db list
.\storage_demo.exe $db search 3 4
.\storage_demo.exe $db show 2
~~~

Document 2 survives. Its passage IDs remain 3 and 4. The final command should
report Passage not found because passage 2 belonged to document 1.
Foreign keys are enabled per connection. ON DELETE CASCADE removes child rows.
A new search index is built before publishing the deletion, so the application
does not serve deleted vectors. Logical deletion does not promise secure erasure.

Now add a one-line note to the same file.

~~~powershell
.\storage_demo.exe $db add "New.txt" 3 4 "A manually placed point"
.\storage_demo.exe $db search 3 4
~~~

The new passage matches the query exactly. Its text played no part in choosing
its coordinates. Later the embedding model will handle that part.

## 6. Verify and explain the design

Run .\build-local.ps1. The [storage tests](tests/storage_tests.cpp) deliberately
fail a second passage and check that the first passage, parent and initial
metadata roll back. They cover quoted names, duplicated filenames, bad vectors,
768-dimensional serialization, model mismatch, deletion and damaged data.
The [restart test](tests/restart.cmake) launches separate processes for each command.

The first implementation assumes one active owner and a library that fits in
RAM. Startup rebuilds every index, even for a list operation. Each successful
document mutation temporarily holds the old and new indexes and a write
transaction during the rebuild. This costs time and memory. A larger system
could batch imports, persist versioned index snapshots or maintain indexes
incrementally. SQLite manages journaling here. We have not implemented custom
crash recovery, power-loss testing, at-rest encryption or multi-process index
synchronization.

Interview exercise: document 1 has two passages. The second has 767 coordinates
instead of 768. What should remain in SQLite? What should remain searchable?
Answer: only previously committed documents and the old search index. The new
document and both pending passages must be absent.

