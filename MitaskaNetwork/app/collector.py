"""Fetch and normalize proxy links from explicitly configured public feeds.

This collector never accepts feed URLs from clients, follows redirects only after
re-validating the destination host, and submits candidates only to the authenticated
Mitaska ingestion API. It does not probe arbitrary hosts.
"""
from __future__ import annotations

import os
import re
import socket
from urllib.parse import parse_qs, urlparse

import httpx

from app.network_safety import normalize_proxy_host, UnsafeEndpoint

MAX_FEED_BYTES = 2_000_000
USER_AGENT = "MitaskaProxyCollector/0.1 (+https://github.com/mitsukicleaned-stack/MitaskaIOS)"


def _public_host(host: str) -> bool:
    """Reject literal private, loopback, link-local, multicast and reserved IPs."""
    try:
        address = socket.getaddrinfo(host, None, type=socket.SOCK_STREAM)
    except socket.gaierror:
        return False
    if not address:
        return False
    import ipaddress
    for item in address:
        ip = ipaddress.ip_address(item[4][0].split("%", 1)[0])
        if not ip.is_global:
            return False
    return True


def _approved_url(raw: str, allowed_domains: set[str]) -> bool:
    parsed = urlparse(raw)
    if parsed.scheme != "https" or not parsed.hostname or parsed.username or parsed.password:
        return False
    host = parsed.hostname.lower().rstrip(".")
    if not any(host == domain or host.endswith("." + domain) for domain in allowed_domains):
        return False
    return _public_host(host)


def parse_proxy_links(text: str, source_id: str) -> list[dict]:
    """Parse Telegram MTProto/SOCKS deep links from an explicitly approved feed."""
    import hashlib
    results: dict[str, dict] = {}
    for scheme in ("proxy", "socks"):
        for match in re.findall(rf"(?:tg://|https://t\.me/){scheme}\?[^\s\"'<>]+", text):
            parsed = urlparse(match)
            query = parse_qs(parsed.query)
            server = query.get("server", [""])[0].strip()
            try:
                port = int(query.get("port", ["0"])[0])
            except ValueError:
                continue
            if not 1 <= port <= 65535:
                continue
            try:
                server = normalize_proxy_host(server)
            except UnsafeEndpoint:
                continue
            if scheme == "proxy":
                secret = query.get("secret", [None])[0]
                if not secret:
                    continue
                kind = "mtproto"
                identity = f"mtproto|{server.lower()}|{port}|{secret}"
                candidate = {
                    "id": hashlib.sha256(identity.encode()).hexdigest(),
                    "kind": kind, "host": server, "port": port,
                    "secret": secret, "source_id": source_id,
                }
            else:
                username = query.get("user", [None])[0]
                password = query.get("pass", [None])[0]
                identity = f"socks5|{server.lower()}|{port}|{username or ''}|{password or ''}"
                candidate = {
                    "id": hashlib.sha256(identity.encode()).hexdigest(),
                    "kind": "socks5", "host": server, "port": port,
                    "username": username, "password": password, "source_id": source_id,
                }
            results[candidate["id"]] = candidate
    return list(results.values())


def configured_feeds() -> list[dict]:
    """MITASKA_PROXY_FEEDS is JSON: [{url, source_id, allowed_domain}]."""
    import json
    raw = os.getenv("MITASKA_PROXY_FEEDS", "[]")
    value = json.loads(raw)
    if not isinstance(value, list):
        raise ValueError("MITASKA_PROXY_FEEDS must be a JSON array")
    feeds = []
    for item in value:
        if not isinstance(item, dict):
            continue
        url, source_id, domain = item.get("url"), item.get("source_id"), item.get("allowed_domain")
        if not all(isinstance(x, str) and x for x in (url, source_id, domain)):
            continue
        if not _approved_url(url, {domain.lower().rstrip(".")}):
            continue
        feeds.append({"url": url, "source_id": source_id, "allowed_domain": domain.lower().rstrip(".")})
    return feeds


def collect_once() -> dict:
    api_url = os.environ["MITASKA_INGEST_API"].rstrip("/")
    token = os.environ["MITASKA_INGEST_TOKEN"]
    batches: dict[str, list[dict]] = {}
    with httpx.Client(timeout=httpx.Timeout(10.0, connect=5.0), follow_redirects=False,
                      headers={"User-Agent": USER_AGENT}) as client:
        for feed in configured_feeds():
            try:
                with client.stream("GET", feed["url"]) as response:
                    if response.status_code != 200:
                        continue
                    chunks = []
                    total = 0
                    for chunk in response.iter_bytes():
                        total += len(chunk)
                        if total > MAX_FEED_BYTES:
                            chunks = []
                            break
                        chunks.append(chunk)
                    if not chunks:
                        continue
                    body = b"".join(chunks).decode(response.encoding or "utf-8")
                # Feed hosts are configured and validated before the request. Redirects are disabled.
                candidates = parse_proxy_links(body, feed["source_id"])
                batches.setdefault(feed["source_id"], []).extend(candidates)
            except (httpx.HTTPError, UnicodeError):
                continue

        accepted = rejected = 0
        for source_id, items in batches.items():
            if not items:
                continue
            for offset in range(0, len(items), 500):
                response = client.post(
                    f"{api_url}/internal/v1/candidates",
                    headers={"Authorization": f"Bearer {token}"},
                    json=items[offset:offset + 500],
                )
                response.raise_for_status()
                result = response.json()
                accepted += int(result.get("accepted", 0))
                rejected += int(result.get("rejected_unapproved_source", 0))
    return {"feeds_configured": len(batches), "accepted": accepted, "rejected": rejected}


if __name__ == "__main__":
    print(collect_once())
