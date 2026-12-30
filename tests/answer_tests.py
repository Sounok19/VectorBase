"""Offline tests for citation integrity and grounding fallbacks."""
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ask

quote = "Locks can prevent conflicts."
passage = ask.Passage(17, "notes.txt", "lines 1-2", quote)
fact = dict(answer="They can prevent conflicts.", quote=quote)

class AnswerTests(unittest.TestCase):
    def test_framing(self):
        filename = "a ü.pdf".encode()
        text = b"Locks can\nprevent conflicts."
        data = f"2 3 0 0 {len(filename)} {len(text)}\n".encode()+filename+text
        p, q = ask.decode(data+b"17 0 1 2 9 28\nnotes.txt"+text)
        self.assertEqual(q, passage)
        self.assertEqual(p, ask.Passage(2, "a ü.pdf", "page 3", quote))
        with self.assertRaises(ValueError):
            list(ask.decode(data[:-1]))

    def test_multiple_sources(self):
        other = ask.Passage(1, "lecture.pdf", "page 4", "A thread waits for a lock.")
        f2 = dict(answer="A thread waits.", quote=other.text)
        result = ask.render({"supported":True,"facts":[f2, fact]}, [passage, other])
        self.assertIn("A thread waits. [1]", result)
        self.assertIn("[1] lecture.pdf | page 4 | passage 1", result)
        self.assertIn("[2] notes.txt | lines 1-2 | passage 17", result)

    def test_fail_closed(self):
        for bad in (dict(fact, quote="A made up quote."), dict(fact,answer="Look [9]"),
                    None, {}, dict(fact,quote=""), dict(fact,answer=42)):
            self.assertEqual(ask.render({"supported":True,"facts":[fact,bad]}, [passage]), ask.INVALID)
        self.assertEqual(ask.render({"supported":True,"facts":[]}, [passage]), ask.UNKNOWN)

        for supported, answer in [(False,"Made up"), (True,"The date is not specified.")]:
            response = {"supported":supported, "facts":[dict(fact, answer=answer)]}
            self.assertEqual(ask.render(response, [passage]), ask.UNKNOWN)

    @patch("ask.api")
    def test_prompt_and_validation(self, api):
        self.assertEqual(ask.generate("Why?", []), ask.UNKNOWN)
        api.assert_not_called()
        omitted = ask.Passage(2, "b.pdf", "page 2", "Unrelated data. "*500)
        api.return_value = dict(done=True,done_reason="stop",message={
            "content":json.dumps({"supported":True,"facts":[dict(fact,quote="Unrelated data.")]})})
        self.assertEqual(ask.generate("Why?",[passage,omitted]), ask.INVALID)
        route, request = api.call_args.args
        self.assertEqual(route, "chat")
        self.assertEqual(json.loads(request["messages"][1]["content"])["passages"],[quote])
        api.return_value["message"]["content"] = "{"
        self.assertEqual(ask.generate("Why?",[passage]), ask.INVALID)
        api.return_value["message"]["content"] = '{"supported":true,"facts":[]}'
        api.return_value["done_reason"] = "length"
        self.assertEqual(ask.generate("Why?",[passage]), ask.INVALID)

if __name__ == "__main__":
    unittest.main()
