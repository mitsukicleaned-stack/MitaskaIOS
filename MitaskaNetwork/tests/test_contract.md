# Mitaska Network API verification checklist

Before production:
- [ ] Add automated tests for source allowlisting, authentication, candidate validation, health freshness, and signature verification.
- [ ] Verify Ed25519 signatures in Swift using a pinned public key, not an untrusted key fetched from the same response.
- [ ] Replace development SQLite with PostgreSQL and add schema migrations.
- [ ] Implement a source adapter for each reviewed feed; preserve provenance and license/terms.
- [ ] Implement a restricted probe worker with DNS/IP validation, public-address-only egress, timeouts, rate limits, and Telegram protocol-level checks.
- [ ] Add regional probe quorum and failure thresholds; do not mark a server healthy based on a single TCP connect.
- [ ] Add key rotation and signed key-update procedure.
- [ ] Add abuse prevention, API rate limiting, audit events without secrets, and operational alerts.
- [ ] Run load, security, and failover tests before exposing the API to app users.
