"""Offline API integration: ephemeral database, generated keys, synthetic endpoints."""
import base64
import json
import unittest
from datetime import datetime, timedelta, timezone
from unittest.mock import patch

from cryptography.fernet import Fernet
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
from cryptography.hazmat.primitives.serialization import Encoding, PrivateFormat, NoEncryption
from fastapi.testclient import TestClient
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from sqlalchemy.pool import StaticPool

from app import main


class ApiContractTests(unittest.TestCase):
    def setUp(self):
        self.engine = create_engine("sqlite://", connect_args={"check_same_thread": False}, poolclass=StaticPool)
        main.Base.metadata.create_all(self.engine)
        self.sessions = sessionmaker(bind=self.engine, autoflush=False, expire_on_commit=False)
        signing = Ed25519PrivateKey.generate().private_bytes(Encoding.Raw, PrivateFormat.Raw, NoEncryption())
        self.settings = main.Settings(
            ingest_token="fixture-ingest", probe_tokens=json.dumps({"eu-west": "fixture-eu", "us-west": "fixture-us"}),
            encryption_key=Fernet.generate_key().decode(), signing_private_key=base64.b64encode(signing).decode(),
            allowed_source_ids="fixture", allowed_probe_regions="eu-west,us-west", minimum_healthy_regions=2,
            health_max_age_seconds=180, catalogue_max_age_seconds=300)
        self.patch = patch.multiple(main, settings=self.settings, SessionLocal=self.sessions)
        self.patch.start()
        self.addCleanup(self.patch.stop)
        self.addCleanup(self.engine.dispose)
        self.client = TestClient(main.app)
        self.addCleanup(self.client.close)
        self.candidate = {
            "id": "fixture-1", "kind": "mtproto", "host": "proxy.example", "port": 443,
            "secret": "00112233445566778899aabbccddeeff", "source_id": "fixture"
        }
        self.headers = {"Authorization": "Bearer fixture-ingest"}

    def ingest(self, *candidates):
        return self.client.post("/internal/v1/candidates", json=list(candidates), headers=self.headers)

    def health(self, region, token, reachable=True, latency=30, when=None):
        return self.client.post("/internal/v1/candidates/fixture-1/health",
            json={"probe_region": region, "reachable": reachable, "latency_ms": latency if reachable else None,
                  "checked_at": (when or datetime.now(timezone.utc)).isoformat()},
            headers={"Authorization": "Bearer " + token})

    def catalogue(self):
        response = self.client.get("/v1/catalogue")
        self.assertEqual(response.status_code, 200, response.text)
        envelope = response.json()
        keys = self.client.get("/v1/keys").json()
        self.assertEqual(keys["key_id"], envelope["key_id"])
        canonical = json.dumps(envelope["payload"], sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()
        Ed25519PublicKey.from_public_bytes(base64.b64decode(keys["public_key"])).verify(
            base64.b64decode(envelope["signature"]), canonical)
        return envelope["payload"]["candidates"]

    def test_auth_allowlist_and_required_secret(self):
        self.assertEqual(self.client.post("/internal/v1/candidates", json=[self.candidate]).status_code, 401)
        self.settings.ingest_token = ""
        self.assertEqual(self.client.post("/internal/v1/candidates", json=[self.candidate],
                                         headers={"Authorization": "Bearer "}).status_code, 401)
        self.settings.ingest_token = "fixture-ingest"
        self.assertEqual(self.ingest(dict(self.candidate, source_id="unknown")).json()["accepted"], 0)
        missing = dict(self.candidate)
        del missing["secret"]
        self.assertEqual(self.ingest(missing).status_code, 422)
        self.assertEqual(self.catalogue(), [])

    def test_duplicate_ingestion_encrypted_storage_and_regional_quorum(self):
        self.assertEqual(self.ingest(self.candidate, self.candidate).json()["accepted"], 2)
        with self.sessions() as db:
            row = db.get(main.Candidate, "fixture-1")
            self.assertNotEqual(row.secret_encrypted, self.candidate["secret"])
            self.assertEqual(main.decrypt(row.secret_encrypted), self.candidate["secret"])
        self.assertEqual(self.health("eu-west", "fixture-us").status_code, 401)
        self.assertEqual(self.health("eu-west", "fixture-eu").status_code, 200)
        self.assertEqual(self.catalogue(), [])
        self.assertEqual(self.health("us-west", "fixture-us", latency=65).status_code, 200)
        self.assertEqual(self.catalogue()[0]["latency_ms"], 65)
        self.assertEqual(self.catalogue()[0]["secret"], self.candidate["secret"])
        self.assertEqual(self.health("eu-west", "fixture-eu", reachable=False).status_code, 200)
        self.assertEqual(self.catalogue(), [])

    def test_reused_id_cannot_inherit_health_and_removed_source_is_hidden(self):
        self.assertEqual(self.ingest(self.candidate).status_code, 200)
        self.assertEqual(self.health("eu-west", "fixture-eu").status_code, 200)
        self.assertEqual(self.health("us-west", "fixture-us").status_code, 200)
        self.assertEqual(self.ingest(dict(self.candidate, host="different.example")).status_code, 409)
        self.assertEqual(self.ingest(dict(self.candidate, secret="different")).status_code, 409)
        self.assertEqual(self.catalogue()[0]["host"], "proxy.example")
        self.settings.allowed_source_ids = "other"
        self.assertEqual(self.catalogue(), [])
        q = self.client.get("/internal/v1/probe-queue", params={"probe_region":"eu-west"},
                            headers={"Authorization": "Bearer fixture-eu"})
        self.assertEqual(q.json()["candidates"], [])

    def test_signature_tampering_and_stale_health(self):
        self.assertEqual(self.ingest(self.candidate).status_code, 200)
        old = datetime.now(timezone.utc) - timedelta(seconds=181)
        self.assertEqual(self.health("eu-west", "fixture-eu", when=old).status_code, 200)
        self.assertEqual(self.health("us-west", "fixture-us", when=old).status_code, 200)
        self.assertEqual(self.catalogue(), [])
        envelope = self.client.get("/v1/catalogue").json()
        key = Ed25519PublicKey.from_public_bytes(base64.b64decode(self.client.get("/v1/keys").json()["public_key"]))
        envelope["payload"]["max_age_seconds"] += 1
        altered = json.dumps(envelope["payload"], sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()
        with self.assertRaises(InvalidSignature):
            key.verify(base64.b64decode(envelope["signature"]), altered)


if __name__ == "__main__":
    unittest.main()
