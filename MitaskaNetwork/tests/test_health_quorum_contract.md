# Regional proxy health quorum acceptance tests

- A candidate is not published after one region reports success.
- A candidate is eligible only after at least MITASKA_MINIMUM_HEALTHY_REGIONS distinct approved regions report success within MITASKA_HEALTH_MAX_AGE_SECONDS.
- A fresh failure from a region replaces its previous success for that region.
- Reports from unapproved regions are rejected.
- Reports with naive or future timestamps are rejected.
- Stale candidate health is excluded from the client catalogue.
- Probe workers must test a real Telegram protocol handshake through the proxy, not just TCP reachability.
- Probe workers run from separately isolated regional nodes with strict outbound controls and per-source rate limits.
