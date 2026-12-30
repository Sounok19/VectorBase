"""Offline checks for controlled changes, holdout selection and trace integrity."""
from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"benchmarks"))
import optimize as bench
import optimize_report as report
import ask

class OptimizationTests(unittest.TestCase):
    def test_controls(self):
        base = bench.VARIANTS["baseline"]
        self.assertEqual(base,(3,"original",ask.MODEL))
        for n,settings in bench.VARIANTS.items():
            if n!="baseline":
                self.assertEqual(sum(a!=b for a,b in zip(base,settings)),1)
        hold=bench.read(Path(bench.__file__).with_name("holdout.json"))
        campus=bench.read(Path(bench.__file__).with_name("campus.json"))
        self.assertFalse({q[0] for q in hold} & {q[0] for q in campus["cases"]})
        for _,label,expected in hold:
            if label:
                self.assertIn(expected,campus["documents"][label])

    @patch("ask.api")
    def test_prompt_and_model(self, api):
        api.return_value={"done":True,"done_reason":"stop","message":{
            "content":'{"supported":false,"facts":[]}'}}
        hits=[ask.Passage(1,"doc","page 1","A sample passage.")]
        ask.generate("Why?",hits)
        original=api.call_args.args[1]
        self.assertEqual(original["model"],ask.MODEL)
        self.assertEqual(original["messages"][0]["content"],ask.SYSTEM)
        ask.generate("Why?",hits,model=ask.LARGE,prompt="focused")
        changed=api.call_args.args[1]
        self.assertEqual(changed["model"],ask.LARGE)
        self.assertEqual(changed["messages"][0]["content"],ask.FOCUSED)
        self.assertEqual(original["messages"][1],changed["messages"][1])
        self.assertEqual(original["options"],changed["options"])

    def test_selection_priority(self):
        def row(v,w,g,t):
            return dict(variant=v,withheld=w,grounded=g,median_s=t)
        choices=[row("baseline",4,12,1),row("one",3,11,1),
                 row("five",4,8,4),row("focused",4,9,7),row("large",4,9,5)]
        self.assertEqual(report.challenger(choices),"large")

    def test_resume_and_replay(self):
        with tempfile.TemporaryDirectory() as d:
            out=Path(d)
            variants={"baseline":bench.VARIANTS["baseline"],"focused":bench.VARIANTS["focused"]}
            data=dict(documents={"A":"Document A","B":"Document B","C":"Document C"},
                      variants=variants,selection="test",retrieval="hybrid",
                      tune=[["Who?",None,None]], holdout=[["When?",None,None]])
            bench.dump(out/"plan.json",data)
            rows=[]
            for n,(k,p,m) in variants.items():
                rows.append(dict(case=1,mode="hybrid",question="Who?",variant=n,k=k,prompt=p,model=m,
                    supplied=["A.txt","B.txt","C.txt"],retrieved=["A.txt","B.txt","C.txt"],
                    result=ask.UNKNOWN,retrieval_s=.25,generation_s=.75,total_s=1))
            def save(records):
                (out/"tune.jsonl").write_text("".join(json.dumps(r)+"\n" for r in records))
            save(rows)
            self.assertEqual(report.select(out),"focused")
            with self.assertRaises(ValueError):
                save(rows+rows)
                report.select(out)
            with self.assertRaises(ValueError):
                save(rows[:1])
                report.select(out)
            with self.assertRaises(ValueError):
                save([rows[0],dict(rows[1],prompt="original")])
                report.select(out)
            swapped=list(reversed(rows[1]["supplied"]))
            with self.assertRaises(ValueError):
                save([rows[0],dict(rows[1],supplied=swapped,retrieved=swapped)])
                report.select(out)

if __name__=="__main__":
    unittest.main()
