# Mitaska Connect Android integration

Pinned upstream Telegram Android 13.4.6: 4a0740dc2a41e53bbb563eee9dafdcf3999bb8d7.

The preparation script patches exactly the checked upstream ApplicationLoader and ProxyListActivity source anchors, copies the core JAR, and generates build-time endpoint/public-key configuration. It refuses a different commit or an already patched checkout. Without a configured HTTPS endpoint and pinned Ed25519 key, the native integration is inactive; the settings entry explains that no live catalogue is configured.

- Application lifecycle: update while foregrounded, cancel polling in background, track the selected account.
- Default automatic mode: bounded native Telegram checkProxy measurements, device latency ranking, cooldown and failure event handling.
- User controls: automatic, verified catalogue selection, off. Native proxy overrides relinquish automatic ownership.
- Cache: signed envelope stored app-privately and reverified before use; no expired cache used for a new connection.
- No Mitaska API receives Telegram chat payloads.

The compile-only workflow verifies the Android overlay against the pinned upstream; it does not produce a full Telegram APK. A real Telegram build requires the owner's app identity, server configuration, legal distribution preparation, and phone/network testing.

## Offline test APK

See `../test-stand`. It uses the same core against an independently signed synthetic catalogue and simulated transport. No INTERNET permission, production signing key, Telegram login, or real proxy connection is included. Build with Gradle 8.10.2 and Android SDK 35, or use the Mitaska Offline Test APK workflow artifact.
