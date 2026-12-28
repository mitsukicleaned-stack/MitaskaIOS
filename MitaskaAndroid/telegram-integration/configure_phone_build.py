"""Configure a disposable pinned Telegram Android checkout for a private phone test.

No account credentials are stored in this repository. Without a developer-owned
Telegram identity this produces an explicitly OFFLINE preview (no INTERNET).
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET

UPSTREAM = "4a0740dc2a41e53bbb563eee9dafdcf3999bb8d7"
PACKAGE = "com.mitaska.client"
APP_ID = PACKAGE + ".web"
SAMPLE_PACKAGE = PACKAGE + ".lab"
SAMPLE_APP_ID = SAMPLE_PACKAGE + ".web"
ANDROID = "{http://schemas.android.com/apk/res/android}"
TOOLS = "{http://schemas.android.com/tools}"
ET.register_namespace("android", ANDROID[1:-1])
ET.register_namespace("tools", TOOLS[1:-1])

def replace_one(source, pattern, value):
    result, count = re.subn(pattern, lambda _: value, source)
    if count != 1:
        raise SystemExit("Pinned build anchor mismatch: " + pattern[:80])
    return result

def write_xml(path, tree):
    tree.write(path, encoding="utf-8", xml_declaration=True)

def dummy_google_services(app_id=APP_ID):
    # Syntactic resources only; this is not a real Firebase project.
    def client(package):
        return {
            "client_info": {
                "mobilesdk_app_id": "1:000000000000:android:0000000000000000000000",
                "android_client_info": {"package_name": package}
            },
            "api_key": [{"current_key": "MITASKA_NO_FIREBASE_CONFIG"}],
            "oauth_client": [],
            "services": {"appinvite_service": {"other_platform_oauth_client": []}}
        }
    return {"project_info": {"project_number": "000000000000", "project_id": "mitaska-local-test"},
            "client": [client(p) for p in ("org.telegram.messenger", "org.telegram.messenger.beta",
                                        "org.telegram.messenger.web", app_id)],
            "configuration_version": "1"}

def configure(root, fixture_source):
    if subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip() != UPSTREAM:
        raise SystemExit("Wrong upstream revision")
    api_id = os.getenv("MITASKA_TELEGRAM_API_ID", "").strip()
    api_hash = os.getenv("MITASKA_TELEGRAM_API_HASH", "").strip()
    sample_flag = os.getenv("MITASKA_USE_UPSTREAM_SAMPLE", "0")
    if sample_flag not in ("0", "1"):
        raise SystemExit("MITASKA_USE_UPSTREAM_SAMPLE must be 0 or 1")
    sample = sample_flag == "1"
    if sample and (api_id or api_hash):
        raise SystemExit("Sample identity cannot be combined with owner credentials")
    if bool(api_id) != bool(api_hash):
        raise SystemExit("Both developer API credentials must be configured together")
    live = bool(api_id) or sample
    if not sample and live and (not api_id.isdigit() or not 1 <= int(api_id) <= 2_147_483_647 or
                 not re.fullmatch(r"[a-fA-F0-9]{32}", api_hash) or int(api_id) == 4):
        raise SystemExit("Invalid or upstream-owned Telegram application identity")
    label = "Mitaska Lab" if sample else ("Mitaska" if live else "Mitaska Preview")
    package = SAMPLE_PACKAGE if sample else PACKAGE
    app_id = SAMPLE_APP_ID if sample else APP_ID
    mode = "sample-test" if sample else ("network" if live else "offline-preview")
    module = root / "TMessagesProj"
    app = root / "TMessagesProj_AppStandalone"
    props = root / "gradle.properties"
    text = props.read_text()
    text = replace_one(text, r"(?m)^APP_PACKAGE=.*$", "APP_PACKAGE=" + package)
    text = replace_one(text, r"(?m)^APP_VERSION_NAME=.*$", "APP_VERSION_NAME=0.2.0-test")
    text = replace_one(text, r"(?m)^org.gradle.jvmargs=.*$", "org.gradle.jvmargs=-Xmx4g -XX:MaxMetaspaceSize=1g")
    props.write_text(text)
    buildvars = module / "src/main/java/org/telegram/messenger/BuildVars.java"
    original = buildvars.read_text()
    if sample:
        # Telegram documents this identity in its open source as testing-only.
        # Preserve it only from the pinned upstream checkout. Never print or copy its hash.
        if not re.search(r"public static int APP_ID\s*=\s*4;", original) or not re.search(
                r'public static String APP_HASH\s*=\s*"[a-fA-F0-9]{32}";', original):
            raise SystemExit("Pinned upstream sample identity not found")
    else:
        text = replace_one(original, r"public static int APP_ID\s*=\s*\d+;", "public static int APP_ID = " + (api_id if live else "0") + ";")
        text = replace_one(text, r'public static String APP_HASH\s*=\s*"[^"]*";', 'public static String APP_HASH = "' + (api_hash if live else "") + '";')
        buildvars.write_text(text)

    # One ABI for the first physical phone; keep every required native target.
    build = app / "build.gradle"
    text = replace_one(build.read_text(), r'abiFilters "armeabi-v7a", "arm64-v8a", "x86", "x86_64"', 'abiFilters "arm64-v8a"')
    text = replace_one(text, r"minSdk 23", "minSdk 26")
    text = replace_one(text, r'(?s)(debug \{\s*)storeFile file\("\.\./TMessagesProj/config/release\.keystore"\)', 'debug {\n            storeFile file("../TMessagesProj/config/mitaska-debug.keystore")')
    build.write_text(text)
    # Also restrict the Android library's native build, not merely final APK packaging.
    library_build = module / "build.gradle"
    text = replace_one(library_build.read_text(), r"defaultConfig \{\s*minSdk 23", 'defaultConfig {\n        minSdk 23\n        ndk { abiFilters "arm64-v8a" }')
    library_build.write_text(text)

    # Build-only dummy Google resources, not other developers' Firebase project.
    # Real Firebase setup is not required for this no-push internal build.
    google = dummy_google_services(app_id)
    for target in (module / "google-services.json", app / "google-services.json"):
        target.write_text(json.dumps(google))
    loader = module / "src/main/java/org/telegram/messenger/ApplicationLoader.java"
    text = loader.read_text()
    text = replace_one(text, r"app\.initPushServices\(\);", "// Mitaska internal phone test: no Firebase push registration.")
    loader.write_text(text)

    # Label and icon belong to Mitaska, not the upstream trademark.
    for resource in (module / "src/main/res").glob("values*/strings.xml"):
        source = resource.read_text(encoding="utf-8")
        updated = re.sub(r'(<string name="AppName">)[^<]*(</string>)', lambda m: m[1]+label+m[2], source)
        if updated != source:
            resource.write_text(updated, encoding="utf-8")
    icon = module / "src/main/res/drawable/mitaska_phone_icon.xml"
    icon.write_text("""<vector xmlns:android="http://schemas.android.com/apk/res/android"
        android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">
        <path android:fillColor="#102B34" android:pathData="M0,0h108v108h-108z"/>
        <path android:fillColor="#74E4C8" android:pathData="M18,78V28h14l22,27 22,-27h14v50H75V51L54,76 33,51v27z"/>
        </vector>""")
    base_manifest = module / "src/main/AndroidManifest.xml"
    standalone = module / "config/release/AndroidManifest_standalone.xml"
    main_manifest = app / "src/main/AndroidManifest.xml"
    for path in (base_manifest, standalone, main_manifest):
        tree = ET.parse(path)
        manifest = tree.getroot()
        application = manifest.find("application")
        if application is None:
            raise SystemExit("Application manifest missing")
        # Disable backup of test account/session configuration.
        if path == base_manifest:
            if live:
                ET.SubElement(application, "service", {
                    ANDROID+"name":"org.telegram.messenger.mitaska.MitaskaFeedJob",
                    ANDROID+"permission":"android.permission.BIND_JOB_SERVICE",
                    ANDROID+"exported":"true"})
            application.set(ANDROID + "allowBackup", "false")
            application.set(ANDROID + "restoreAnyVersion", "false")
        if path == standalone:
            application.set(ANDROID + "label", label)
            application.set(ANDROID + "icon", "@drawable/mitaska_phone_icon")
            application.set(ANDROID + "roundIcon", "@drawable/mitaska_phone_icon")
            application.set(ANDROID + "usesCleartextTraffic", "false")
            replace = application.get(TOOLS + "replace", "")
            application.set(TOOLS + "replace", replace + ",android:usesCleartextTraffic")
            for name in ("firebase_messaging_auto_init_enabled", "firebase_analytics_collection_enabled"):
                ET.SubElement(application, "meta-data", {ANDROID+"name":name, ANDROID+"value":"false"})
            if not live:
                # Highest priority overlay removes INTERNET even if a dependency requests it.
                ET.SubElement(manifest, "uses-permission", {ANDROID+"name":"android.permission.INTERNET", TOOLS+"node":"remove"})
        for alias in application.findall("activity-alias"):
            alias.set(ANDROID+"icon", "@drawable/mitaska_phone_icon")
            alias.set(ANDROID+"roundIcon", "@drawable/mitaska_phone_icon")
            # Our entry screen contains an explicit third-party-client disclosure.
            for intent in list(alias.findall("intent-filter")):
                if any(cat.get(ANDROID+"name") in ("android.intent.category.LAUNCHER","android.intent.category.MULTIWINDOW_LAUNCHER") for cat in intent.findall("category")):
                    alias.remove(intent)
        # The base application also has a launcher on LaunchActivity; remove only its launcher intent.
        for activity in application.findall("activity"):
            if activity.get(ANDROID+"name") == "org.telegram.ui.LaunchActivity":
                for intent in list(activity.findall("intent-filter")):
                    if any(cat.get(ANDROID+"name") in ("android.intent.category.LAUNCHER","android.intent.category.MULTIWINDOW_LAUNCHER") for cat in intent.findall("category")):
                        activity.remove(intent)
        if path == standalone:
            tag = ET.SubElement(application, "activity", {ANDROID+"name":"org.telegram.messenger.mitaska.MitaskaPhoneEntry",
                ANDROID+"exported":"true", ANDROID+"theme":"@android:style/Theme.Material.NoActionBar", ANDROID+"label":label})
            intent = ET.SubElement(tag, "intent-filter")
            ET.SubElement(intent, "action", {ANDROID+"name":"android.intent.action.MAIN"})
            ET.SubElement(intent, "category", {ANDROID+"name":"android.intent.category.LAUNCHER"})
            if not live:
                ET.SubElement(application, "activity", {ANDROID+"name":"com.mitaska.teststand.MainActivity",
                    ANDROID+"exported":"false", ANDROID+"theme":"@android:style/Theme.Material.NoActionBar"})
        write_xml(path,tree)

    dest = module / "src/main/java/org/telegram/messenger/mitaska/MitaskaPhoneEntry.kt"
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(ENTRY.replace("__LIVE__", "true" if live else "false").replace("__SAMPLE__", "true" if sample else "false"))
    if not live:
        target = module / "src/main/java/com/mitaska/teststand/MainActivity.kt"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(fixture_source.read_text())
    (root / "mitaska-build-mode.txt").write_text(mode)
    print("Configured Mitaska phone build:", mode)

ENTRY = """package org.telegram.messenger.mitaska

import android.app.Activity
import android.os.Bundle
import android.content.Intent
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import org.telegram.ui.LaunchActivity

class MitaskaPhoneEntry : Activity() {
    private val live = __LIVE__
    private val sample = __SAMPLE__
    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        val view = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            val p = (24 * resources.displayMetrics.density).toInt()
            setPadding(p, p, p, p)
        }
        view.addView(TextView(this).apply { text = if (sample) "Mitaska Lab" else "Mitaska"; textSize = 30f })
        view.addView(TextView(this).apply {
            text = if (sample) "Внутренняя тестовая сборка с ограниченным образцом API Telegram. Mitaska Connect автоматически проверяет публичные прокси. Их операторы видят IP и время подключения. Только для выделенного тестового аккаунта; не распространять. Push-уведомления отключены. При ошибке API_ID_PUBLISHED_FLOOD прекратите проверку."
            else if (live) "Неофициальный клиент, использующий Telegram API. Публичные прокси видят ваш IP. Списки обновляются в фоне по безлимитной сети. Push-уведомления отключены."
            else "Офлайн-проверка клиента. Интернет отключён, авторизация и отправка сообщений недоступны. Не вводите личные данные."
            textSize = 16f
        })
        view.addView(Button(this).apply {
            text = if (live) "Продолжить в клиент" else "Открыть интерфейс клиента (офлайн)"
            setOnClickListener { startActivity(Intent(this@MitaskaPhoneEntry, LaunchActivity::class.java)) }
        })
        if (!live) view.addView(Button(this).apply {
            text = "Проверить Mitaska Connect (симуляция)"
            setOnClickListener {
                startActivity(Intent().setClassName(this@MitaskaPhoneEntry, "com.mitaska.teststand.MainActivity"))
            }
        })
        setContentView(view)
    }
}
"""

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("checkout", type=Path)
    parser.add_argument("fixture_source", type=Path)
    a = parser.parse_args()
    configure(a.checkout.resolve(), a.fixture_source.resolve())
