# Mitaska Global Network API

First backend increment for Mitaska Connect. Provides a small catalogue API and authenticated ingestion endpoints.

## Run locally

```bash
cd MitaskaNetwork
python -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt
cp .env.example .env
# Set all three secrets before starting; never commit .env.
uvicorn app.main:app --reload
```

The API is available at `http://127.0.0.1:8000`; OpenAPI docs at `/docs`.

## Endpoints

- `GET /health` — liveness.
- `GET /v1/keys` — Ed25519 public verification key.
- `GET /v1/catalogue?region=...` — fresh, healthy candidates sorted by latency, signed with Ed25519.
- `POST /internal/v1/candidates` — authenticated batch ingestion from explicitly approved source IDs.
- `POST /internal/v1/candidates/{id}/health` — authenticated health result submission by a trusted probe worker.

## Security boundaries

- Configure a unique Fernet key, Ed25519 signing key, and high-entropy ingestion token before running. The service refuses signing/credential operations when keys are absent.
- Proxy secrets and SOCKS credentials are encrypted at rest. Do not log request bodies, credentials, or catalogue payloads.
- Only source IDs in `MITASKA_ALLOWED_SOURCE_IDS` may ingest candidates. Do not accept arbitrary URLs from clients and do not scrape unreviewed lists.
- Health endpoints accept results from a separately operated trusted worker. This API does not scan arbitrary hosts or ports.
- The health value means only what the trusted probe worker measured. A TCP-open result is not proof that Telegram authentication or messaging works.
- Public proxies are untrusted infrastructure. Do not send message content to Mitaska servers; clients should connect directly to Telegram through the proxy.
- Deploy behind TLS, rate limits, network access controls, secret rotation, backups, and monitoring. Use PostgreSQL in production.

## Current limitations

This is a backend scaffold, not a deployed production service. The catalogue starts empty. No public proxy sources, scheduled collector, Telegram-protocol probe, iOS polling, or automatic client failover is enabled yet. SQLite is for local development only; set `MITASKA_DATABASE_URL` to PostgreSQL in production.
