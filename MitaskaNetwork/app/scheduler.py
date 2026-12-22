"""Long-running scheduler for configured discovery feeds.

Run as a separate worker process: python -m app.scheduler
The scheduler never performs arbitrary port scans. Telegram reachability must be
reported by separately managed, region-approved Telegram-protocol probe workers.
"""
from __future__ import annotations

import logging
import os

from apscheduler.schedulers.blocking import BlockingScheduler
from apscheduler.triggers.interval import IntervalTrigger
from sqlalchemy import select, delete

from app.collector import collect_once
from app.main import Candidate, HealthObservation, SessionLocal

logging.basicConfig(level=os.getenv("LOG_LEVEL", "INFO"))
logger = logging.getLogger("mitaska.scheduler")


def collect_job() -> None:
    try:
        result = collect_once()
        # Do not log endpoint data, secrets, or feed response bodies.
        logger.info("proxy discovery completed: feeds=%s accepted=%s rejected=%s",
                    result["feeds_configured"], result["accepted"], result["rejected"])
    except Exception:
        logger.exception("proxy discovery job failed")


def expire_stale_job() -> None:
    """Remove stale candidates from the published pool without deleting provenance."""
    from datetime import datetime, timedelta, timezone
    from app.main import settings
    cutoff = datetime.now(timezone.utc) - timedelta(seconds=settings.catalogue_max_age_seconds)
    with SessionLocal.begin() as db:
        stale = db.scalars(select(Candidate).where(
            Candidate.reachable.is_(True),
            Candidate.checked_at.is_not(None),
            Candidate.checked_at < cutoff,
        )).all()
        for item in stale:
            item.reachable = False
            item.latency_ms = None
    logger.info("stale candidate expiry completed: count=%s", len(stale))


def purge_dead_job() -> None:
    """Remove old, repeatedly observed dead candidates and their health records."""
    from datetime import datetime, timedelta, timezone
    from app.main import settings
    now = datetime.now(timezone.utc)
    cutoff = now - timedelta(hours=24)
    fresh = now - timedelta(seconds=settings.health_max_age_seconds)
    allowed = {r.strip() for r in settings.allowed_probe_regions.split(",") if r.strip()}
    removed = 0
    with SessionLocal.begin() as db:
        rows = db.scalars(select(Candidate).where(
            Candidate.created_at <= cutoff, Candidate.reachable.is_(False)
        ).with_for_update()).all()
        for row in rows:
            observations = db.scalars(select(HealthObservation).where(
                HealthObservation.candidate_id == row.id)).all()
            if any(o.reachable for o in observations):
                continue
            failed = {o.probe_region for o in observations
                      if o.probe_region in allowed and not o.reachable
                      and fresh <= (o.checked_at if o.checked_at.tzinfo else
                                    o.checked_at.replace(tzinfo=timezone.utc)) <= now}
            if len(failed) < settings.minimum_healthy_regions:
                continue
            db.execute(delete(HealthObservation).where(HealthObservation.candidate_id == row.id))
            db.delete(row)
            removed += 1
    logger.info("dead candidate purge completed: count=%s", removed)


def main() -> None:
    scheduler = BlockingScheduler(timezone="UTC")
    scheduler.add_job(collect_job, IntervalTrigger(minutes=5), id="proxy-discovery",
                      max_instances=1, coalesce=True)
    scheduler.add_job(expire_stale_job, IntervalTrigger(minutes=2), id="expire-stale",
                      max_instances=1, coalesce=True)
    scheduler.add_job(purge_dead_job, IntervalTrigger(minutes=10), id="purge-dead",
                      max_instances=1, coalesce=True)
    scheduler.start()


if __name__ == "__main__":
    main()
