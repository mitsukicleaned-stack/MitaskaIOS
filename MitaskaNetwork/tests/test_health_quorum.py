import unittest
from datetime import datetime, timedelta, timezone

from app.main import HealthObservation, evaluate_health_quorum


class HealthQuorumTests(unittest.TestCase):
    def observation(self, region, reachable=True, latency=50, age_seconds=5):
        return HealthObservation(
            id=f"candidate:{region}",
            candidate_id="candidate",
            probe_region=region,
            reachable=reachable,
            latency_ms=latency if reachable else None,
            checked_at=datetime.now(timezone.utc) - timedelta(seconds=age_seconds),
        )

    def test_one_region_is_not_enough(self):
        count, latency, _ = evaluate_health_quorum([self.observation("eu-west")])
        self.assertEqual(count, 1)
        self.assertIsNone(latency)

    def test_two_distinct_regions_make_candidate_eligible(self):
        count, latency, freshness = evaluate_health_quorum([
            self.observation("eu-west", latency=40),
            self.observation("us-west", latency=60),
        ])
        self.assertEqual(count, 2)
        self.assertEqual(latency, 60)
        self.assertIsNotNone(freshness)

    def test_latest_failure_replaces_previous_success_in_same_region(self):
        count, latency, _ = evaluate_health_quorum([
            self.observation("eu-west", reachable=True, latency=20, age_seconds=20),
            self.observation("eu-west", reachable=False, age_seconds=2),
            self.observation("us-west", reachable=True, latency=55),
        ])
        self.assertEqual(count, 1)
        self.assertIsNone(latency)

    def test_stale_observations_are_excluded(self):
        count, latency, _ = evaluate_health_quorum([
            self.observation("eu-west", age_seconds=900),
            self.observation("us-west", age_seconds=900),
        ])
        self.assertEqual(count, 0)
        self.assertIsNone(latency)


if __name__ == "__main__":
    unittest.main()
