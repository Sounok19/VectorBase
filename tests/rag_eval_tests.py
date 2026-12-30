from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"benchmarks"))
import rag_report as rr

class TestEval(unittest.TestCase):
    def setUp(self):
        self.data = dict(documents={"A":"Loan for 14 days.", "B":"Loan for 4 days."},
                         cases=[["How long?", "A", "14 days"],["Fee?",None,None]], k=2)
        self.row = dict(case=1, mode="semantic", question="How long?",
                        retrieved=["B.txt","A.txt"], supplied=["B.txt","A.txt"],
                        retrieval_s=.25, generation_s=.75, total_s=1,
                        result='14 days [1]\n\nSources\n[1] A.txt | lines 1-1 | passage 1\n    "Loan for 14 days."')

    def test_match(self):
        self.assertFalse(rr.matches("14 days", "4 days"))
        self.assertTrue(rr.matches("Thursday", "Thursdays"))
        r = rr.score(self.row,self.data)
        self.assertEqual(r["rank"],2)
        self.assertTrue(r["passed"])
        wrong = dict(self.row,result=self.row["result"].replace("14 days [1]","4 days [1]"))
        self.assertFalse(rr.score(wrong,self.data)["passed"])

    def test_irrelevant_extra_and_fabrication(self):
        extra = self.row["result"].replace("[1]\n\n","[1] [2]\n\n")
        extra += '\n[2] B.txt | lines 1-1 | passage 2\n    "Loan for 4 days."'
        r = rr.score(dict(self.row,result=extra),self.data)
        self.assertEqual((r["relevant_citations"],r["citations"]),(1,2))
        self.assertFalse(r["passed"])
        with self.assertRaises(ValueError):
            rr.score(dict(self.row,result=extra.replace("4 days.","5 days.")),self.data)

    def test_missing_and_unanswerable(self):
        for result in [rr.UNKNOWN,rr.INVALID]:
            self.assertFalse(rr.score(dict(self.row,result=result),self.data)["passed"])
            case = dict(self.row,case=2,question="Fee?")
            self.assertTrue(rr.score(dict(case,result=result),self.data)["passed"])
            self.assertFalse(rr.score(case,self.data)["passed"])

    def test_incomplete_pairs(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/"fixture.json").write_text(rr.json.dumps(self.data))
            (p/"runs.jsonl").write_text(rr.json.dumps(self.row))
            with self.assertRaisesRegex(ValueError,"Incomplete"):
                rr.report(p)

if __name__=="__main__":
    unittest.main()
