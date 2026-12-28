# Mitaska Global Network API

First backend increment for Mitaska Connect. Provides a small catalogue API and authenticated ingestion endpoints.

## Run locally with PostgreSQL

```bash
cd MitaskaNetwork
cp .env.example .env
# Generate and set POSTGRES_PASSWORD, MITASKA_ENCRYPTION_KEY,
# MITASKA_SIGNING_PRIVATE_KEY and MITASKA_INGEST_TOKEN.
# Keep .env private; never commit it.
docker compose up --build -d
docker compose logs -f api collector
```

The API is bound to localhost at `http://127.0.0.1:8000`; OpenAPI docs at `/docs`.
The collector runs on a five-minute schedule. With `MITASKA_PROXY_FEEDS=[]`, it intentionally discovers nothing until reviewed feed sources are configured. For local Python-only development, install requirements and run `uvicorn app.main:app --reload`.

## Endpoints

- `GET /health` — liveness.
- `GET /v1/keys` — Ed25519 public verification key.
- `GET /v1/catalogue?region=...` — fresh, healthy candidates sorted by latency, signed with Ed25519.
- `POST /internal/v1/candidates` — authenticated batch ingestion from explicitly approved source IDs.
- `POST /internal/v1/candidates/{id}/health` — authenticated regional health result submission by an approved probe worker. A candidate needs a quorum of distinct approved regions before publication.

## Security boundaries

- Configure a unique Fernet key, Ed25519 signing key, and high-entropy ingestion token before running. The service refuses signing/credential operations when keys are absent.
- Proxy secrets and SOCKS credentials are encrypted at rest. Do not log request bodies, credentials, or catalogue payloads.
- Only source IDs in `MITASKA_ALLOWED_SOURCE_IDS` may ingest candidates. Do not accept arbitrary URLs from clients and do not scrape unreviewed lists.
- Health endpoints accept results from a separately operated trusted worker. This API does not scan arbitrary hosts or ports.
- The health value means only what the trusted probe worker measured. A TCP-open result is not proof that Telegram authentication or messaging works.
- Public proxies are untrusted infrastructure. Do not send message content to Mitaska servers; clients should connect directly to Telegram through the proxy.
- Deploy behind TLS, rate limits, network access controls, secret rotation, backups, and monitoring. Use PostgreSQL in production.

## Current limitations

This is a backend scaffold, not a deployed production service. The catalogue starts empty. The scheduler and collector are implemented but require reviewed feeds and deployment secrets. Regional Telegram-protocol probe workers, iOS polling, and automatic client failover are not yet implemented. SQLite is for local development only; Docker Compose uses PostgreSQL.
