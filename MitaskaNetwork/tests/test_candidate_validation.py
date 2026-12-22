import unittest
from pydantic import ValidationError

from app.main import CandidateInput


class CandidateValidationTests(unittest.TestCase):
    def candidate(self, **updates):
        data = {"id": "candidate", "kind": "mtproto", "host": "proxy.example",
                "port": 443, "source_id": "operator-curated"}
        data.update(updates)
        return CandidateInput(**data)

    def test_missing_default_mtproto_secret_is_rejected(self):
        with self.assertRaises(ValidationError):
            self.candidate()

    def test_private_endpoint_is_rejected(self):
        with self.assertRaises(ValidationError):
            self.candidate(host="127.0.0.1", secret="secret")

    def test_valid_host_normalizes_without_dns(self):
        result = self.candidate(host="PROXY.example.", secret="secret")
        self.assertEqual(result.host, "proxy.example")

    def test_cross_kind_credentials_rejected(self):
        with self.assertRaises(ValidationError):
            self.candidate(kind="socks5", secret="secret")
        with self.assertRaises(ValidationError):
            self.candidate(secret="secret", username="user")
