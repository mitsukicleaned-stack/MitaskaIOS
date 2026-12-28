import unittest
from datetime import datetime, timedelta, timezone
from types import SimpleNamespace

from app.scheduler import should_purge_candidate


class CleanupPolicyTests(unittest.TestCase):
    def setUp(self):
        self.now = datetime.now(timezone.utc)
        self.cutoff = self.now - timedelta(seconds=180)
        self.allowed = {"eu-west", "us-west", "ap-southeast"}

    def item(self, region, reachable, age=10):
        return SimpleNamespace(
            probe_region=region,
            reachable=reachable,
            checked_at=self.now - timedelta(seconds=age),
        )

    def test_requires_two_fresh_negative_regions(self):
        observations = [self.item("eu-west", False), self.item("us-west", False)]
        self.assertTrue(should_purge_candidate(
            observations, self.now, self.cutoff, self.allowed, 2))

    def test_one_negative_region_is_not_enough(self):
        self.assertFalse(should_purge_candidate(
            [self.item("eu-west", False)], self.now, self.cutoff, self.allowed, 2))

    def test_fresh_positive_region_prevents_deletion(self):
        observations = [
            self.item("eu-west", False),
            self.item("us-west", False),
            self.item("ap-southeast", True),
        ]
        self.assertFalse(should_purge_candidate(
            observations, self.now, self.cutoff, self.allowed, 2))

    def test_old_positive_observation_does_not_block_current_failure_quorum(self):
        observations = [
            self.item("eu-west", False),
            self.item("us-west", False),
            self.item("ap-southeast", True, age=900),
        ]
        self.assertTrue(should_purge_candidate(
            observations, self.now, self.cutoff, self.allowed, 2))

    def test_stale_failures_do_not_count(self):
        observations = [
            self.item("eu-west", False, age=900),
            self.item("us-west", False, age=900),
        ]
        self.assertFalse(should_purge_candidate(
            observations, self.now, self.cutoff, self.allowed, 2))


if __name__ == "__main__":
    unittest.main()
