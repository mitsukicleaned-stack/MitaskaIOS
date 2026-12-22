# Telegram Android integration contract

Target upstream: https://github.com/DrKLO/Telegram. The current Mitaska repository is still the iOS upstream tree; these Android sources are an isolated integration overlay and are not yet part of a compiled Telegram Android application.

## Add the core module

Copy or link MitaskaAndroid/core into the Telegram Android Gradle workspace and add it as a project dependency of TMessagesProj. Add TelegramAndroidProxyApplier.kt to the org.telegram.messenger.mitaska source package.

The adapter uses existing Telegram Android proxy primitives:
- org.telegram.utils.proxy.ProxySettings builder;
- SharedConfig.ProxyInfo, SharedConfig.addProxy and SharedConfig.saveProxyList;
- ConnectionsManager.setProxySettings;
- MessagesController.getGlobalMainSettings.

These are the same native proxy pathways used by Telegram Android; do not create a second VPN tunnel or route chat payloads through the Mitaska API.

## Lifecycle wiring still required

1. Construct CatalogueVerifier with the Ed25519 public key pinned at build time.
2. Construct ProxyCatalogueRepository with the HTTPS catalogue endpoint.
3. Construct a single ProxyConnectionController(ProxyFailoverManager(applier), repository::fetch, applier::disable) in the application-owned scope. Restore mode from app preferences; default to AUTOMATIC.
4. Start controller.runRefreshLoop() while the application is active. Cancel its job when inactive; restart after network restoration. The loop refreshes immediately and then every two minutes by default.
5. Instantiate TelegramConnectionFailoverMonitor(controller, scope) on the main thread and close it on account change or destruction. Connection timeouts are tied to the candidate that was active when the timeout started.
6. Wire the settings UI to controller.selectManual(id), enableAutomatic(), and disable(). Persist mode and selected ID; restore the existing native transport selection before refreshing. The controller serializes changes and ignores old timeout events.
7. Collect controller.status to display applied candidate and catalogue availability. Native Telegram connection state must be shown separately: applying a proxy is not proof of connectivity. Device-local proxy measurements, a durable signed cache and complete Android lifecycle/UI wiring remain required.

Do not ship with a placeholder public key or HTTP endpoint. A valid catalogue requires the server signing key and two separately deployed trusted probe regions. Never put Telegram API hash, ingestion tokens, or proxy credentials in the APK.
