"""VectorBase local REST API. Run a single Uvicorn worker on loopback."""
import csv
import os
from pathlib import Path
import sqlite3
import subprocess
from typing import Annotated, Literal

from fastapi import FastAPI, Query, Request, Response, UploadFile
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, ConfigDict, Field, field_validator
from starlette.middleware.trustedhost import TrustedHostMiddleware

from api_library import Library, LibraryError, MAX_BYTES, ROOT, WORKERS, validate_name
import ask
import local_embeddings

Mode = Literal["hybrid","semantic"]
Model = Literal["qwen2.5:1.5b","qwen2.5:3b"]
Prompt = Literal["original","focused"]


class Health(BaseModel):
    status: Literal["ready","degraded"]
    ollama: bool
    workers_ready: bool
    available_models: list[str]


class Document(BaseModel):
    id: int
    filename: str
    type: Literal["txt","pdf"]
    created_at: str
    passages: int


class Chunk(BaseModel):
    id: int
    ordinal: int
    text: str
    page: int
    first_line: int
    last_line: int


class Detail(Document):
    chunks: list[Chunk]


class Search(BaseModel):
    model_config = ConfigDict(extra="forbid",json_schema_extra={
        "example":{"question":"How can I prevent circular wait?","mode":"hybrid","k":3}})
    question: str = Field(min_length=1,max_length=1000)
    mode: Mode = "hybrid"
    k: int = Field(default=3,ge=1,le=5,strict=True)

    @field_validator("question")
    @classmethod
    def normalize(cls, value):
        text=ask.clean(value)
        if not text or len(text.encode())>1000:
            raise ValueError("Enter a question up to 1000 UTF-8 bytes.")
        return text


class Ask(Search):
    model: Model = ask.MODEL
    prompt: Prompt = "original"


class Source(BaseModel):
    document_id: int
    passage_id: int
    filename: str
    location: str


class Hit(Source):
    rank: int
    text: str


class Results(BaseModel):
    mode: Mode
    retrieval_s: float
    hits: list[Hit]


class Citation(Source):
    number: int
    quote: str


class Answer(BaseModel):
    status: Literal["answered","abstained","blocked"]
    answer: str
    citations: list[Citation]
    model: Model
    prompt: Prompt
    mode: Mode
    k: int
    retrieval_s: float
    generation_s: float
    total_s: float


def create_app(path: Path):
    library = Library(path)
    app = FastAPI(title="VectorBase",version="1.0.0",description=(
        "Local document search and cited answers. Upload a PDF or TXT, then try search and ask. "
        "Use a single server worker. All documents share one library."))
    app.add_middleware(TrustedHostMiddleware,allowed_hosts=["127.0.0.1","localhost","[::1]"])

    @app.middleware("http")
    async def local_requests(request: Request, call_next):
        origin=request.headers.get("origin")
        if origin and origin!=str(request.base_url).rstrip("/"):
            return JSONResponse({"detail":"Use the local API origin."},status_code=403)
        if request.method=="POST":
            length=request.headers.get("content-length","")
            if not length.isdecimal() or len(length)>18:
                return JSONResponse({"detail":"Send a Content-Length header."},status_code=411)
            limit=MAX_BYTES+65536 if request.url.path=="/documents" else 16384
            if int(length)>limit:
                return JSONResponse({"detail":"Request exceeds the size limit."},status_code=413)
        response=await call_next(request)
        response.headers["Cache-Control"]="no-store"
        return response

    @app.exception_handler(LibraryError)
    async def document_error(request,exc):
        return JSONResponse({"detail":str(exc)},status_code=exc.status)

    @app.exception_handler(sqlite3.Error)
    @app.exception_handler(OSError)
    @app.exception_handler(subprocess.TimeoutExpired)
    @app.exception_handler(RuntimeError)
    @app.exception_handler(ValueError)
    async def backend_error(request,exc):
        if isinstance(exc,(TimeoutError,subprocess.TimeoutExpired)):
            return JSONResponse({"detail":"Local operation timed out."},status_code=504)
        if isinstance(exc,sqlite3.Error):
            return JSONResponse({"detail":"Library storage unavailable."},status_code=503)
        if isinstance(exc,ValueError) and "Top passage" in str(exc):
            return JSONResponse({"detail":"Passage too large for the model context."},status_code=422)
        return JSONResponse({"detail":"Check the local workers, Ollama service and model versions."},status_code=503)

    @app.get("/health",tags=["Service"])
    def health() -> Health:
        """Check local Ollama and workers without running inference."""
        online=True
        try:
            names={m["name"] for m in local_embeddings.api("tags",timeout=3)["models"]}
        except (OSError,RuntimeError,ValueError,KeyError):
            names=set()
            online=False
        workers=all(p.is_file() for p in WORKERS.values())
        required={ask.MODEL,local_embeddings.MODEL}
        return Health(status="ready" if workers and required<=names else "degraded",
                      workers_ready=workers,ollama=online,
                      available_models=sorted(names & (required | {ask.LARGE})))

    @app.post("/documents",status_code=201,tags=["Documents"])
    def upload(file: UploadFile, response: Response) -> Document:
        """Index one PDF or UTF-8 TXT up to 10 MiB. Wait for embeddings before publishing."""
        validate_name(file.filename)
        doc=library.upload(file.filename,file.file.read(MAX_BYTES+1))
        response.headers["Location"]=f'/documents/{doc["id"]}'
        return Document(**doc)

    @app.get("/documents",tags=["Documents"])
    def documents() -> list[Document]:
        """List indexed files without embedding coordinates."""
        return [Document(**doc) for doc in library.list()]

    @app.get("/documents/{document_id}",tags=["Documents"])
    def document(document_id:int,offset:Annotated[int,Query(ge=0,le=2147483647)]=0,
                 limit:Annotated[int,Query(ge=1,le=100)]=20) -> Detail:
        """Inspect stored passages. Page and line fields use zero when inapplicable."""
        return Detail(**library.detail(document_id,offset,limit))

    @app.delete("/documents/{document_id}",status_code=204,tags=["Documents"])
    def remove(document_id:int) -> Response:
        """Permanently delete a document and its passages from this library."""
        library.remove(document_id)
        return Response(status_code=204)

    @app.post("/search",tags=["Retrieval"])
    def search(body:Search) -> Results:
        """Return up to k ranked source passages without calling the generator."""
        return Results(**library.search(body.question,body.mode,body.k))

    @app.post("/ask",tags=["Retrieval"])
    def answer(body:Ask) -> Answer:
        """Generate a cited answer or report abstained / blocked. Raw drafts stay private."""
        return Answer(**library.answer(**body.model_dump()))

    # Expose only the UI assets and the three aggregate benchmark tables.
    app.mount("/assets", StaticFiles(directory=ROOT / "frontend"), name="assets")

    @app.get("/", include_in_schema=False)
    def home():
        return FileResponse(ROOT / "frontend" / "index.html")

    @app.get("/benchmarks", tags=["Evaluation"])
    def benchmarks() -> dict[str, list[dict[str, str]]]:
        """Read the saved search, retrieval and tuning measurements."""
        tables = {}
        for name, lesson in (("engine", "08"), ("rag", "10"), ("optimization", "11")):
            path = ROOT / "results" / f"lesson-{lesson}" / "summary.csv"
            if not path.is_file():
                tables[name] = []
                continue
            with path.open(encoding="utf-8-sig", newline="") as source:
                tables[name] = list(csv.DictReader(source))
        return tables

    return app


app=create_app(Path(os.environ.get("VECTORBASE_API_DB",ROOT/"data"/"api.sqlite")))

