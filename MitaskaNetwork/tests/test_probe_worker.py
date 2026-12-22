import subprocess
import unittest
from unittest.mock import patch

from app.probe_worker import run_checker
from app.network_safety import UnsafeEndpoint


class ProbeWorkerTests(unittest.TestCase):
    candidate = {"host": "8.8.8.8", "port": 443}

    def result(self, code, stdout):
        return subprocess.CompletedProcess(["checker"], code, stdout, "")

    @patch("app.probe_worker.subprocess.run")
    def test_infrastructure_or_invalid_result_is_inconclusive(self, run):
        for code, stdout in ((2, ""), (1, '{"reachable": false}'), (0, "invalid"),
                             (0, '{"reachable": true}'), (0, '{"reachable": 1}'),
                             (0, '{"reachable":true,"latency_ms":true}')):
            with self.subTest(code=code, stdout=stdout):
                run.return_value = self.result(code, stdout)
                self.assertIsNone(run_checker(["checker"], self.candidate))

    @patch("app.probe_worker.subprocess.run")
    def test_success_and_explicit_negative_preserved(self, run):
        run.return_value = self.result(0, '{"reachable": true, "latency_ms": 12}')
        self.assertEqual(run_checker(["checker"], self.candidate),
                         {"reachable": True, "latency_ms": 12})
        run.return_value = self.result(0, '{"reachable": false, "latency_ms": null}')
        self.assertEqual(run_checker(["checker"], self.candidate),
                         {"reachable": False, "latency_ms": None})

    @patch("app.probe_worker.subprocess.run")
    @patch("app.probe_worker.resolve_public_proxy", side_effect=UnsafeEndpoint("unsafe"))
    def test_unsafe_endpoint_never_starts_checker(self, resolve, run):
        self.assertIsNone(run_checker(["checker"], self.candidate))
        run.assert_not_called()

    @patch("app.probe_worker.subprocess.run")
    @patch("app.probe_worker.resolve_public_proxy", return_value="8.8.8.8")
    def test_custom_checker_receives_pinned_ip(self, resolve, run):
        run.return_value = self.result(0, '{"reachable": true, "latency_ms": 12}')
        self.assertIsNotNone(run_checker(["checker"], {"host": "proxy.example", "port": 443}))
        self.assertIn('"host": "8.8.8.8"', run.call_args.kwargs["input"])
        self.assertNotIn("proxy.example", run.call_args.kwargs["input"])
