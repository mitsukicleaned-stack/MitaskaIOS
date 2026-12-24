"""Prepare a disposable, pinned upstream checkout for a compile-only overlay test.

Does not modify the user's repository, supply credentials, or build a distributable APK.
"""
from pathlib import Path
import argparse
import base64
import json
import os
from urllib.parse import urlsplit
import shutil
import subprocess

UPSTREAM_SHA = "4a0740dc2a41e53bbb563eee9dafdcf3999bb8d7"
OVERLAY = Path(__file__).resolve().parent
MARKER = "// BEGIN MITASKA OVERLAY"
DEPENDENCIES = """
// BEGIN MITASKA OVERLAY
dependencies {
    implementation files('libs/mitaska-core.jar')
    implementation 'org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0'
    implementation 'org.jetbrains.kotlinx:kotlinx-serialization-json:1.7.3'
    implementation 'com.squareup.okhttp3:okhttp:4.12.0'
    implementation 'net.i2p.crypto:eddsa:0.3.0'
}
// END MITASKA OVERLAY
"""

def replace_once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise SystemExit("Pinned upstream hook mismatch: " + old[:100])
    return text.replace(old, new, 1)


def patch_lifecycle(source: str) -> str:
    anchor = "        ProxyRotationController.init();"
    return replace_once(source, anchor, anchor + "\n        org.telegram.messenger.mitaska.MitaskaRuntime.install(this);")


def patch_settings(source: str) -> str:
    source = replace_once(source, "    private int rowCount;", "    private int rowCount;\n    private int mitaskaRow;")
    source = replace_once(source, "        useProxyRow = rowCount++;", "        useProxyRow = rowCount++;\n        mitaskaRow = rowCount++;")
    source = replace_once(source, "            if (position == useProxyRow) {\n                if (SharedConfig.currentProxy == null)", """            if (position == mitaskaRow) {
                org.telegram.messenger.mitaska.MitaskaRuntime.showSettings(getParentActivity());
            } else if (position == useProxyRow) {
                org.telegram.messenger.mitaska.MitaskaRuntime.nativeOverride();
                if (SharedConfig.currentProxy == null)""")
    source = replace_once(source, "                SharedConfig.proxyRotationEnabled = !SharedConfig.proxyRotationEnabled;", "                org.telegram.messenger.mitaska.MitaskaRuntime.nativeOverride();\n                SharedConfig.proxyRotationEnabled = !SharedConfig.proxyRotationEnabled;")
    source = replace_once(source, "                SharedConfig.ProxyInfo info = proxyList.get(position - proxyStartRow);\n                useProxySettings = true;", "                org.telegram.messenger.mitaska.MitaskaRuntime.nativeOverride();\n                SharedConfig.ProxyInfo info = proxyList.get(position - proxyStartRow);\n                useProxySettings = true;")
    source = replace_once(source, "                    if (position == proxyAddRow) {\n                        textCell.setText", "                    if (position == mitaskaRow) {\n                        textCell.setText(\"Mitaska Connect\", true);\n                    } else if (position == proxyAddRow) {\n                        textCell.setText")
    source = replace_once(source, "            return position == useProxyRow || position == rotationRow", "            return position == mitaskaRow || position == useProxyRow || position == rotationRow")
    source = replace_once(source, "            } else if (position == proxyAddRow || position == deleteAllRow) {", "            } else if (position == mitaskaRow || position == proxyAddRow || position == deleteAllRow) {")
    source = replace_once(source, "            } else if (position == proxyAddRow) {\n                presentFragment(new ProxySettingsActivity());", "            } else if (position == proxyAddRow) {\n                org.telegram.messenger.mitaska.MitaskaRuntime.nativeOverride();\n                presentFragment(new ProxySettingsActivity());")
    return source


def build_configuration() -> str:
    endpoint = os.getenv("MITASKA_CATALOGUE_ENDPOINT", "").strip()
    key = os.getenv("MITASKA_CATALOGUE_PUBLIC_KEY", "").strip()
    if bool(endpoint) != bool(key):
        raise SystemExit("Configure both endpoint and public key, or neither for compile-only.")
    if endpoint:
        url = urlsplit(endpoint)
        if url.scheme != "https" or not url.hostname or url.username or url.password or url.fragment:
            raise SystemExit("Catalogue must be a valid HTTPS URL.")
        if len(base64.b64decode(key, validate=True)) != 32:
            raise SystemExit("Expected 32-byte Ed25519 public key.")
    def kotlin_string(value):
        return json.dumps(value).replace("$", "\\$")
    return ("package org.telegram.messenger.mitaska\\n\\ninternal object MitaskaBuildConfiguration {\\n"
            + "    const val LAB_POOL = " + ("true" if not endpoint and (os.getenv("MITASKA_USE_UPSTREAM_SAMPLE") == "1" or (os.getenv("MITASKA_TELEGRAM_API_ID") and os.getenv("MITASKA_TELEGRAM_API_HASH"))) else "false") + "\\n"
            + "    const val ENDPOINT = " + kotlin_string(endpoint) + "\\n"
            + "    const val PUBLIC_KEY = " + kotlin_string(key) + "\\n}\\n").replace("\\n", "\n")


def prepare(checkout: Path, jar: Path) -> None:
    actual = subprocess.check_output(
        ["git", "-C", str(checkout), "rev-parse", "HEAD"], text=True
    ).strip()
    if actual != UPSTREAM_SHA:
        raise SystemExit(f"Unexpected Telegram revision: {actual}")
    if not jar.is_file():
        raise SystemExit("Build the Mitaska core JAR before applying the overlay")
    module = checkout / "TMessagesProj"
    build = module / "build.gradle"
    original = build.read_text(encoding="utf-8")
    if "com.android.library" not in original:
        raise SystemExit("Unexpected Android project layout")
    if MARKER in original:
        raise SystemExit("Overlay already applied; start from a clean upstream checkout")
    destination = module / "src/main/java/org/telegram/messenger/mitaska"
    lib = module / "libs/mitaska-core.jar"
    if destination.exists() or lib.exists():
        raise SystemExit("Refusing to overwrite an existing Mitaska integration")
    application = module / "src/main/java/org/telegram/messenger/ApplicationLoader.java"
    settings = module / "src/main/java/org/telegram/ui/ProxyListActivity.java"
    patched_application = patch_lifecycle(application.read_text(encoding="utf-8"))
    patched_settings = patch_settings(settings.read_text(encoding="utf-8"))
    configuration = build_configuration()
    if "const val LAB_POOL = true" in configuration:
        assets = module / "src/main/assets"
        assets.mkdir(parents=True, exist_ok=True)
        shutil.copy2(OVERLAY / "mitaska_seed.txt", assets / "mitaska_seed.txt")
    destination.mkdir(parents=True)
    lib.parent.mkdir(parents=True, exist_ok=True)
    for source in sorted(OVERLAY.glob("*.kt")):
        shutil.copy2(source, destination / source.name)
    (destination / "MitaskaBuildConfiguration.kt").write_text(configuration, encoding="utf-8")
    application.write_text(patched_application, encoding="utf-8")
    settings.write_text(patched_settings, encoding="utf-8")
    shutil.copy2(jar, lib)
    build.write_text(original + "\n" + DEPENDENCIES, encoding="utf-8")
    print("Mitaska lifecycle and settings overlay prepared at pinned revision.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("checkout", type=Path)
    parser.add_argument("core_jar", type=Path)
    args = parser.parse_args()
    prepare(args.checkout.resolve(), args.core_jar.resolve())

