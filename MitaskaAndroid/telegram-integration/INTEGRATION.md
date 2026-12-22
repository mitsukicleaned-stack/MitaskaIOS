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
3. On app startup/network restoration, fetch and verify the catalogue before selecting any proxy.
4. Construct ProxyFailoverManager(TelegramAndroidProxyApplier()); restore the current Telegram proxy ID if it is present in the catalogue.
5. Observe Telegram connection-state notifications. If the active proxy remains in ConnectionStateConnectingToProxy beyond a bounded grace period, call onActiveProxyFailed(). Cancel the timer as soon as the connection returns to connected.
6. Periodically refresh the catalogue with WorkManager; never run a tight background polling loop.
7. Add an opt-out/manual proxy control and show the selected proxy's health state.

Do not ship with a placeholder public key or HTTP endpoint. A valid catalogue requires the server signing key and two separately deployed trusted probe regions. Never put Telegram API hash, ingestion tokens, or proxy credentials in the APK.
