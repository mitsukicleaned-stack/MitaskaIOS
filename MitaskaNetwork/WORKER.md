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
