"""Read-only smoke test for a running VectorBase API with the sample course notes."""
import httpx
import json


def main():
    with httpx.Client(base_url="http://127.0.0.1:8000",trust_env=False,
                      timeout=httpx.Timeout(200,connect=4)) as client:
        def request(method,route,**kwargs):
            response=client.request(method,route,**kwargs)
            response.raise_for_status()
            return response.json()
        health=request("GET","/health")
        documents=request("GET","/documents")
        if not documents:
            raise SystemExit("Use POST /documents to add samples/CS301.pdf first.")
        body={"question":"How can I prevent circular wait?","mode":"hybrid","k":3}
        hits=request("POST","/search",json=body)
        result=request("POST","/ask",json=body)
        for citation in result["citations"]:
            hit=next(h for h in hits["hits"] if h["passage_id"]==citation["passage_id"])
            assert citation["quote"] in hit["text"]
        print(json.dumps(dict(health=health,documents=documents,search=hits,answer=result),
                         indent=2))

if __name__=="__main__":
    try:
        main()
    except httpx.ConnectError:
        raise SystemExit("Start serve-api.ps1 in another terminal first.")
