"""Validate untrusted proxy destinations without allowing private-network access."""
from __future__ import annotations

import ipaddress
import re
import socket

_LABEL = re.compile(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?", re.ASCII)


class UnsafeEndpoint(ValueError):
    """The endpoint is malformed or cannot safely be contacted."""


def _global_ip(value: str):
    ip = ipaddress.ip_address(value)
    normalized = getattr(ip, "ipv4_mapped", None) or ip
    if isinstance(ip, ipaddress.IPv6Address) and (
            ip.sixtofour is not None or ip.teredo is not None or
            ip in ipaddress.ip_network("64:ff9b::/96") or
            ip in ipaddress.ip_network("64:ff9b:1::/48")):
        raise UnsafeEndpoint("Proxy address uses an unsupported transition network")
    if (not normalized.is_global or normalized.is_multicast or
            normalized.is_unspecified or normalized.is_reserved or
            normalized.is_loopback or normalized.is_link_local or
            normalized.is_private or getattr(normalized, "is_site_local", False)):
        raise UnsafeEndpoint("Proxy address is not globally routable")
    return normalized


def normalize_proxy_host(value: str) -> str:
    """Reject unsafe literals and malformed hostnames; do not make DNS requests."""
    value = value.strip().lower().rstrip(".")
    if not value or "%" in value or len(value) > 253:
        raise UnsafeEndpoint("Invalid proxy host")
    try:
        ipaddress.ip_address(value)
    except ValueError:
        # Prevent non-canonical IPv4 numeric aliases and local/single-label names.
        if "." not in value or not re.search(r"[a-z]", value):
            raise UnsafeEndpoint("Invalid proxy hostname")
        if not all(_LABEL.fullmatch(label) for label in value.split(".")):
            raise UnsafeEndpoint("Invalid proxy hostname")
        return value
    return str(_global_ip(value))


def resolve_public_proxy(host: str, port: int) -> str:
    """Resolve once, reject any unsafe answer, and return one validated literal.

    Pass this literal to the protocol library; never give the original hostname
    to a second resolver. A mixed public/private answer is denied entirely.
    """
    host = normalize_proxy_host(host)
    if not 1 <= port <= 65535:
        raise UnsafeEndpoint("Invalid proxy port")
    try:
        return str(_global_ip(host))
    except UnsafeEndpoint:
        raise
    except ValueError:
        pass
    try:
        answers = socket.getaddrinfo(host, port, type=socket.SOCK_STREAM)
    except (OSError, UnicodeError) as exc:
        raise UnsafeEndpoint("Proxy DNS resolution failed") from exc
    if not answers:
        raise UnsafeEndpoint("Proxy DNS returned no addresses")
    verified = [_global_ip(answer[4][0]) for answer in answers]
    return str(verified[0])
