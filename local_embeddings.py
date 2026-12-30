"""Local Nomic embeddings shared by the SQLite importer and retrieval benchmark."""
import http.client
import json
import math
import re

MODEL = "nomic-embed-text:latest"
DIMS = 768

def api(route, body=None, *, timeout=180):
    # Direct loopback connection. Do not use system proxies or follow redirects.
    conn = http.client.HTTPConnection("127.0.0.1", 11434, timeout=timeout)
    try:
        conn.request("GET" if body is None else "POST", "/api/" + route,
                     None if body is None else json.dumps(body).encode(),
                     {"Content-Type": "application/json"})
        reply = conn.getresponse()
        if reply.status != 200:
            raise RuntimeError(f"Ollama {route} returned HTTP {reply.status}. Check the model and input length.")
        return json.loads(reply.read())
    finally:
        conn.close()

def revision():
    for item in api("tags")["models"]:
        if item["name"] == MODEL and re.fullmatch("[0-9a-f]{64}",item["digest"]):
            return item["digest"]
    raise RuntimeError("Local nomic-embed-text:latest is missing. Check the running Ollama server.")

def validate(vectors, count):
    if not isinstance(vectors,list) or len(vectors) != count:
        raise ValueError("Wrong number of vectors from Ollama")
    for v in vectors:
        if not isinstance(v,list) or len(v)!=DIMS or not all(
            type(x) in (int,float) and math.isfinite(x) and abs(x)<=1.001 for x in v
        ) or not 0.999 < math.fsum(x*x for x in v) < 1.001:
            raise ValueError("Expected finite, normalized 768D vectors")
    return vectors

def embed(texts, *, query=False, batch=16):
    if batch<1 or any(not text.strip() for text in texts):
        raise ValueError("Provide nonempty inputs and a positive batch size")
    prefix = "search_query: " if query else "search_document: "
    result = []
    for start in range(0,len(texts),batch):
        inputs = [prefix+t for t in texts[start:start+batch]]
        data = api("embed", {"model":MODEL, "input":inputs, "truncate":False,
                             "keep_alive":"10m", "options":{"num_thread":6}})
        result.extend(validate(data["embeddings"],len(inputs)))
    return result
