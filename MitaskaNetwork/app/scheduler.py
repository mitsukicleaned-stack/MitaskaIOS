"""Long-running scheduler for configured discovery feeds.

Run as a separate worker process: python -m app.scheduler
The scheduler never performs arbitrary port scans. Telegram reachability must be
reported by separately managed, region-approved Telegram-protocol probe workers.
"""
from __future__ import annotations

import logging
import os
import time

from apscheduler.schedulers.blocking import BlockingScheduler
from apscheduler.triggers.interval import IntervalTrigger
from sqlalchemy import select

from app.collector import collect_once
from app.main import Candidate, SessionLocal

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
            Candidate.active.is_(True),
            Candidate.checked_at.is_not(None),
            Candidate.checked_at < cutoff,
        )).all()
        for item in stale:
            item.active = False
    logger.info("stale candidate expiry completed: count=%s", len(stale))


def main() -> None:
    scheduler = BlockingScheduler(timezone="UTC")
    scheduler.add_job(collect_job, IntervalTrigger(minutes=5), id="proxy-discovery",
                      max_instances=1, coalesce=True, next_run_time=None)
    scheduler.add_job(expire_stale_job, IntervalTrigger(minutes=2), id="expire-stale",
                      max_instances=1, coalesce=True, next_run_time=None)
    scheduler.start()


if __name__ == "__main__":
    main()
