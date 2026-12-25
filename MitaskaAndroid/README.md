# Mitaska Android integration

This directory contains the Android-side proxy engine that will be integrated into the Telegram Android client. It is deliberately kept separate from the existing iOS source tree.

## Upstream base

- Telegram Android source: https://github.com/DrKLO/Telegram
- Upstream proxy primitives: `SharedConfig.ProxyInfo`, `ConnectionsManager.checkProxy(...)`, and `ConnectionsManager.setProxySettings(...)`.
- Do not copy credentials into logs or analytics. Proxy providers are untrusted; the client connects directly to Telegram through the selected proxy.

## Current scope

The `core` module is a platform-neutral Kotlin/JVM library for:
- fetching and verifying the signed Mitaska catalogue (Ed25519);
- rejecting expired catalogues and malformed endpoints;
- deterministic latency-based selection with switch hysteresis;
- immediate failover after the active proxy is reported unavailable.

The module does not yet contain Telegram's UI or native Telegram transport. The next integration step is to place this core in a maintained fork of Telegram Android and implement `TelegramProxyApplier` against the exact upstream revision. We must not present this library alone as a Telegram client or APK.

## Build

Requires JDK 17 and Gradle 8.10+:

```powershell
cd MitaskaAndroid
gradle :core:test
```

No paid service or Apple tooling is required. The GitHub Actions workflow runs the same JVM tests for free within available GitHub Actions limits.

## Local development

The backend can be run separately from `MitaskaNetwork`. Do not configure public feeds or publish a proxy catalogue until at least two independently operated probe regions are deployed. A Windows PC can run the API locally, but a phone on the same Wi-Fi cannot reach the PC's `127.0.0.1`; use the PC's LAN address and Windows Firewall only for local development.
