"""Offline tests of the exact-head and image transport review contract."""
import hashlib
import io
import json
import unittest

from PIL import Image
from review_artifact_screenshots import parse_requests, to_preview, validate_metadata


class ReviewTests(unittest.TestCase):
    def setUp(self):
        self.request = {"artifact": 123, "run": 456, "head": "a" * 40, "images": ["ok.png"]}
        self.artifact = {"id": 123, "expired": False, "size_in_bytes": 1000,
                         "workflow_run": {"id": 456, "head_sha": "a" * 40}}
        self.run = {"id": 456, "head_sha": "a" * 40, "status": "completed", "conclusion": "success"}

    def test_exact_metadata(self):
        self.assertEqual(parse_requests(json.dumps([self.request])), [self.request])
        validate_metadata(self.request, self.artifact, self.run)

    def test_reject_wrong_head_and_failed_run(self):
        with self.assertRaises(ValueError):
            validate_metadata({**self.request, "head": "b" * 40}, self.artifact, self.run)
        with self.assertRaises(ValueError):
            validate_metadata(self.request, self.artifact, {**self.run, "conclusion": "failure"})
        with self.assertRaises(ValueError):
            validate_metadata(self.request, {**self.artifact, "expired": True}, self.run)

    def test_reject_unsafe_names_and_inputs(self):
        for changes in ({"images": ["../secret.png"]}, {"images": ["x.png", "x.png"]},
                        {"artifact": "123"}, {"head": "main"}, {"run": True}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                parse_requests(json.dumps([{**self.request, **changes}]))

    def test_preserve_size_and_digest(self):
        stream = io.BytesIO()
        Image.new("RGB", (37, 19), (20, 120, 200)).save(stream, "PNG")
        source = stream.getvalue()
        width, height, digest, preview = to_preview(source)
        self.assertEqual((width, height), (37, 19))
        self.assertEqual(digest, hashlib.sha256(source).hexdigest())
        with Image.open(io.BytesIO(preview)) as image:
            self.assertEqual(image.format, "JPEG")
            self.assertEqual(image.size, (37, 19))


if __name__ == "__main__":
    unittest.main()
