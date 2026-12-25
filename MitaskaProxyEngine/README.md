# MitaskaProxyEngine

Initial, standalone Swift package for MitaskaIOS automatic Telegram proxy selection.

## Scope in this first increment

- Typed MTProto and SOCKS5 endpoint model.
- Pluggable catalog discovery interface.
- Pluggable Telegram end-to-end health-check interface.
- Freshness-aware, latency-based selection with hysteresis to prevent flapping.
- Unit tests for selection decisions.

## Deliberate limitations

This is an engine foundation, not a live proxy network. No public proxy sources are configured, no endpoints are collected, and no network probes are performed by this package yet. The production iOS adapter must use Telegram's existing connection stack for end-to-end checks and apply proxy changes through supported Telegram networking APIs.

## Security requirements

- Configure and review catalog sources explicitly; do not crawl arbitrary URLs.
- Do not probe arbitrary hosts or ports. Use source allowlists and strict egress controls.
- Treat public proxies as untrusted. Never claim that a proxy is safe solely because it is reachable.
- Never log MTProto secrets, SOCKS credentials, account identifiers, or message content.
- Keep credentials encrypted at rest and restrict access to proxy secrets.
- Return only validated, fresh endpoints to clients; sign catalog responses and use TLS.
- Do not route message contents through Mitaska infrastructure. Clients connect to Telegram through the selected proxy.

## Next integration steps

1. Add an iOS adapter around Telegram's existing proxy configuration and connectivity checks.
2. Implement allowlisted catalog adapters and a server-side collector.
3. Add persistent health history and regional probe workers.
4. Expose a signed, versioned API for clients.
5. Add failover tests on real iOS devices, including session continuity and push notifications.
