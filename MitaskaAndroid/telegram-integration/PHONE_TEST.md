# Mitaska — private phone-test candidate

The Android phone preview is built from pinned official Telegram Android 13.4.6
(commit 4a0740dc2a41e53bbb563eee9dafdcf3999bb8d7) and the Mitaska overlay. It is
not the small offline core-only application.

## First phone check (no server or API credentials)
- Download the verified Mitaska-Preview-ARM64 artifact from the phone-preview
  workflow after it has succeeded. Extract the APK from the ZIP.
- Android 8.0+ (API 26), ARM64 only. It has a new package
  `com.mitaska.client.web`, a Mitaska icon, and an independent debug signature.
- Open Mitaska Preview. Check the entry screen, then open the actual client's
  offline interface and the Mitaska Connect simulator.
- Test automatic selection, simulated transport failure, manual selection,
  disabled mode, signed catalogue tampering and expiry.
- Do not enter a Telegram phone number or login code in the offline preview.
  The build intentionally removes INTERNET permission. It does not log in,
  send messages, contact proxy servers, or test an actual MTProto connection.
- Report installation failure, startup crash, UI screenshot and phone model /
  Android version. No account ID, session data, credentials, or proxy secrets
  are needed for a bug report.

## Real network build (not publicly distributed)
Obtain the project owner's own API identity at https://my.telegram.org
(API development tools). The public repository's offline workflow deliberately
does not accept secret values. For a separately authorized private/local build,
set `MITASKA_TELEGRAM_API_ID` and `MITASKA_TELEGRAM_API_HASH` in the private
environment; do not commit them or publish the test APK. A client APK necessarily
contains its app identity, so CI secrets do not hide it from someone inspecting
the resulting APK.

To activate automatic proxy selection, separately configure a reachable HTTPS
catalogue URL (`MITASKA_CATALOGUE_ENDPOINT`) and its 32-byte pinned Ed25519
public key (`MITASKA_CATALOGUE_PUBLIC_KEY`). The private signing key always
remains on the catalogue service; no server deployment is performed by this
repository. Without a catalogue, native user-selected proxies remain possible,
but Mitaska Connect will display that its live catalogue is unconfigured.

Run the build in the same pinned Android checkout, with JDK 17, SDK 36, NDK
27.2.12479018, CMake 3.22.1, core JAR and native archives from upstream.
Apply `prepare_upstream.py`, then `configure_phone_build.py` with the
test-stand MainActivity.kt path. Generate an independent debug keystore
at TMessagesProj/config/mitaska-debug.keystore with alias androidkey and
password android for a **test build only**, then assemble
`:TMessagesProj_AppStandalone:assembleAfatDebug`. Public CI keys are ephemeral;
an APK signed by another debug key must be uninstalled before reinstalling it.
This is not a release signing configuration.

Network builds still require a real app identity, physical-device testing,
actual catalogue and probe validation, push/service configuration, and the
required open-source licence notices and source availability before release.


## Mitaska Lab: documented upstream sample identity (internal only)
Telegram's [developer documentation](https://core.telegram.org/api/obtaining_api_id#using-telegram-s-open-source-code)
permits its open-source sample application identity for testing only. To build
an internal network-enabled ARM64 APK on Linux/WSL with the required SDK:

```bash
bash MitaskaAndroid/telegram-integration/build_private_phone.sh --sample "$HOME/mitaska-private-builds"
```

The script retains the identity from the exact pinned upstream and does not
require owner API ID/hash. It writes a private APK with package
`com.mitaska.client.lab.web` (Mitaska Lab), distinct from the normal client.
Use only a dedicated test account, not a primary account. Stop if Telegram
returns API_ID_PUBLISHED_FLOOD or another account restriction; do not retry
in a loop. Never upload or publicly distribute the sample APK.
Public CI verifies compilation then discards the APK. The owner still needs
an independent registered application identity before distribution.

Local build configuration regression tests:
```bash
cd MitaskaAndroid/telegram-integration
python3 -m unittest -v test_phone_modes
```
