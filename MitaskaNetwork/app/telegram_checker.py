"""Real Telegram connectivity probe using the unauthenticated help.getConfig method.

The checker receives one proxy candidate as JSON on stdin and emits only
reachability and elapsed milliseconds. It never signs in, stores a user session,
or logs the proxy credentials.
"""
from __future__ import annotations

import asyncio
import json
import os
import sys
import time

from telethon import TelegramClient, connection, functions
from telethon.sessions import MemorySession


def client_options(candidate: dict, api_id: int, api_hash: str) -> dict:
    kind = candidate.get("kind")
    host = candidate.get("host")
    port = candidate.get("port")
    if not isinstance(host, str) or not host or not isinstance(port, int) or not 1 <= port <= 65535:
        raise ValueError("Invalid proxy endpoint")

    options = {
        "session": MemorySession(),
        "api_id": api_id,
        "api_hash": api_hash,
        "timeout": 8,
        "connection_retries": 1,
        "request_retries": 0,
        "auto_reconnect": False,
        "receive_updates": False,
    }
    if kind == "mtproto":
        secret = candidate.get("secret")
        if not isinstance(secret, str) or not secret:
            raise ValueError("MTProto secret is required")
        options["proxy"] = (host, port, secret)
        # Randomized intermediate transport is required for dd-prefixed secrets.
        if secret.lower().startswith("dd"):
            options["connection"] = connection.ConnectionTcpMTProxyRandomizedIntermediate
        else:
            options["connection"] = connection.ConnectionTcpMTProxyIntermediate
    elif kind == "socks5":
        options["proxy"] = {
            "proxy_type": "socks5",
            "addr": host,
            "port": port,
            "username": candidate.get("username"),
            "password": candidate.get("password"),
            "rdns": True,
        }
    else:
        raise ValueError("Unsupported proxy type")
    return options


async def check(candidate: dict, api_id: int, api_hash: str) -> dict:
    client = TelegramClient(**client_options(candidate, api_id, api_hash))
    started = time.monotonic()
    try:
        await asyncio.wait_for(client.connect(), timeout=12)
        # help.getConfig is an official unauthenticated MTProto method.
        await asyncio.wait_for(client(functions.help.GetConfigRequest()), timeout=12)
        elapsed = int((time.monotonic() - started) * 1000)
        return {"reachable": True, "latency_ms": elapsed}
    except Exception:
        return {"reachable": False, "latency_ms": None}
    finally:
        try:
            await client.disconnect()
        except Exception:
            pass


def main() -> None:
    try:
        api_id = int(os.environ["TELEGRAM_API_ID"])
        api_hash = os.environ["TELEGRAM_API_HASH"]
        candidate = json.load(sys.stdin)
        if not isinstance(candidate, dict):
            raise ValueError("Candidate must be a JSON object")
        result = asyncio.run(check(candidate, api_id, api_hash))
    except Exception:
        result = {"reachable": False, "latency_ms": None}
    sys.stdout.write(json.dumps(result, separators=(",", ":")))


if __name__ == "__main__":
    main()
