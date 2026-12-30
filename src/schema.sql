CREATE TABLE library (
    singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    model TEXT NOT NULL CHECK(length(model)>0),
    revision TEXT NOT NULL CHECK(length(revision)>0),
    dimensions INTEGER NOT NULL CHECK(dimensions BETWEEN 1 AND 1000000)
) STRICT;

CREATE TABLE documents (
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK(id BETWEEN 1 AND 2147483647),
    filename TEXT NOT NULL CHECK(length(filename)>0),
    type TEXT NOT NULL CHECK(type IN ('pdf','txt')),
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
) STRICT;

CREATE TABLE passages (
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK(id BETWEEN 1 AND 2147483647),
    document_id INTEGER NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=1),
    text TEXT NOT NULL CHECK(length(text)>0),
    page INTEGER NOT NULL,
    first_line INTEGER NOT NULL,
    last_line INTEGER NOT NULL,
    embedding BLOB CHECK(length(embedding)>0 AND length(embedding)%4=0),
    UNIQUE(document_id,ordinal),
    CHECK((page>0 AND first_line=0 AND last_line=0) OR
          (page=0 AND first_line>0 AND last_line>=first_line))
) STRICT;
