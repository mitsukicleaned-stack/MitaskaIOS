# Collector worker

The collector is a separate scheduled process. Run it every 5–10 minutes using a system scheduler or container platform job:

```bash
python -m app.collector
```

Required environment:
- `MITASKA_PROXY_FEEDS`: JSON array of reviewed HTTPS feed definitions with URL, source ID and exact allowed domain.
- `MITASKA_INGEST_API`: Mitaska API base URL.
- `MITASKA_INGEST_TOKEN`: same high-entropy ingestion token configured on the API.

The collector:
- accepts only operator-configured HTTPS feeds;
- disables redirects and rejects unapproved hosts;
- caps response size and request time;
- parses only Telegram MTProto deep links;
- deduplicates entries and submits batches to the authenticated API.

This is discovery only. It does not establish that a proxy can connect to Telegram. A separate restricted regional probe worker must test the Telegram protocol using an approved Telegram connection check before a candidate can be marked healthy. Never run broad port scans or probe arbitrary addresses. Public proxy endpoints are untrusted; do not expose them as recommended until the required trust and health policy passes.

## Regional Telegram-protocol probe worker

Run one worker per approved region, each with a different `MITASKA_PROBE_TOKEN` matching the region entry in `MITASKA_PROBE_TOKENS` on the API. Never reuse the collector ingestion token for probe nodes.

```bash
MITASKA_INGEST_API=https://your-api-host \
MITASKA_PROBE_REGION=eu-west \
MITASKA_PROBE_TOKEN='region-specific-secret' \
MITASKA_TELEGRAM_PROBE_COMMAND='/opt/mitaska/bin/telegram-probe' \
python -m app.probe_worker
```

The checker is a separately reviewed executable. It receives one JSON candidate on stdin (including proxy secret/credentials) and must return exactly a JSON object like `{"reachable":true,"latency_ms":84}` on stdout after completing a real Telegram protocol connectivity check through that proxy. Return non-zero or `{"reachable":false,"latency_ms":null}` on failure. It must not log input, secrets, account data, or message content. The worker uses no shell and applies a 20-second process timeout.

Schedule the worker every 1–2 minutes on each regional node. The API requires a quorum of at least two distinct approved regions before publishing a proxy. A generic TCP port-open check is not an acceptable implementation of the checker.
