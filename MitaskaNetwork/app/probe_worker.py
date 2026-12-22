"""Regional probe runner.

This process delegates the actual Telegram protocol handshake to a separately
reviewed checker binary. It deliberately has no generic TCP scanner fallback.
"""
from __future__ import annotations

import json
import os
import shlex
import subprocess
from datetime import datetime, timezone

import httpx


def run_checker(command: list[str], candidate: dict) -> dict:
    completed = subprocess.run(
        command,
        input=json.dumps(candidate),
        text=True,
        capture_output=True,
        timeout=20,
        check=False,
    )
    if completed.returncode != 0:
        return {"reachable": False, "latency_ms": None}
    try:
        result = json.loads(completed.stdout)
    except json.JSONDecodeError:
        return {"reachable": False, "latency_ms": None}
    if not isinstance(result, dict) or not isinstance(result.get("reachable"), bool):
        return {"reachable": False, "latency_ms": None}
    latency = result.get("latency_ms")
    if latency is not None and (not isinstance(latency, int) or latency < 0 or latency > 120000):
        return {"reachable": False, "latency_ms": None}
    if result["reachable"] and latency is None:
        return {"reachable": False, "latency_ms": None}
    return {"reachable": result["reachable"], "latency_ms": latency}


def main() -> None:
    api = os.environ["MITASKA_INGEST_API"].rstrip("/")
    token = os.environ["MITASKA_INGEST_TOKEN"]
    region = os.environ["MITASKA_PROBE_REGION"]
    command = shlex.split(os.environ["MITASKA_TELEGRAM_PROBE_COMMAND"])
    if not command:
        raise RuntimeError("MITASKA_TELEGRAM_PROBE_COMMAND must name a reviewed Telegram protocol checker")

    headers = {"Authorization": f"Bearer {token}"}
    with httpx.Client(timeout=httpx.Timeout(25.0, connect=5.0), follow_redirects=False) as client:
        response = client.get(f"{api}/internal/v1/probe-queue",
                              params={"probe_region": region, "limit": 50}, headers=headers)
        response.raise_for_status()
        candidates = response.json().get("candidates", [])
        reported = 0
        for candidate in candidates:
            checked_at = datetime.now(timezone.utc).isoformat()
            try:
                result = run_checker(command, candidate)
            except (subprocess.TimeoutExpired, OSError):
                result = {"reachable": False, "latency_ms": None}
            report = {
                "probe_region": region,
                "reachable": result["reachable"],
                "latency_ms": result["latency_ms"],
                "checked_at": checked_at,
            }
            health = client.post(
                f"{api}/internal/v1/candidates/{candidate['id']}/health",
                headers=headers,
                json=report,
            )
            health.raise_for_status()
            reported += 1
    # Never log candidate details, hostnames, credentials or proxy secrets.
    print(json.dumps({"region": region, "checked": reported}))


if __name__ == "__main__":
    main()
