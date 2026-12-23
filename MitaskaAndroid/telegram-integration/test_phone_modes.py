"""Regression checks for isolated offline, sample and owner build modes."""
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from xml.etree import ElementTree as ET

from configure_phone_build import configure, UPSTREAM, ANDROID, TOOLS

FAKE_SAMPLE_HASH = "a" * 32

class PhoneModesTest(unittest.TestCase):
    def fixture(self, root):
        def write(path, content):
            p = root / path
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(content)
            return p
        write("gradle.properties", "APP_PACKAGE=org.telegram.messenger\nAPP_VERSION_NAME=13.4.6\norg.gradle.jvmargs=-Xmx4g\n")
        write("TMessagesProj/build.gradle", "defaultConfig {\n minSdk 23\n}")
        write("TMessagesProj_AppStandalone/build.gradle", '''defaultConfig {
          minSdk 23
          abiFilters "armeabi-v7a", "arm64-v8a", "x86", "x86_64"
        }
        debug {
          storeFile file("../TMessagesProj/config/release.keystore")
        }''')
        buildvars = write("TMessagesProj/src/main/java/org/telegram/messenger/BuildVars.java",
            'public static int APP_ID = 4;\npublic static String APP_HASH = "' + FAKE_SAMPLE_HASH + '";\n')
        write("TMessagesProj/src/main/java/org/telegram/messenger/ApplicationLoader.java", "app.initPushServices();")
        write("TMessagesProj/src/main/res/values/strings.xml", '<resources><string name="AppName">Telegram</string></resources>')
        (root / "TMessagesProj/src/main/res/drawable").mkdir()
        manifest = '<manifest xmlns:android="http://schemas.android.com/apk/res/android" xmlns:tools="http://schemas.android.com/tools"><application tools:replace="android:label" /></manifest>'
        write("TMessagesProj/src/main/AndroidManifest.xml", manifest)
        standalone = write("TMessagesProj/config/release/AndroidManifest_standalone.xml", manifest)
        write("TMessagesProj_AppStandalone/src/main/AndroidManifest.xml", manifest)
        fixture = write("MainActivity.kt", "// synthetic offline activity")
        return buildvars, standalone, fixture

    def mode(self, env, expected):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            buildvars, manifest, fixture = self.fixture(root)
            with patch.dict(os.environ, env, clear=True), patch("configure_phone_build.subprocess.check_output", return_value=UPSTREAM):
                configure(root, fixture)
            self.assertEqual((root / "mitaska-build-mode.txt").read_text(), expected)
            permissions = ET.parse(manifest).getroot().findall("uses-permission")
            blocked_internet = any(p.get(ANDROID+"name") == "android.permission.INTERNET" and p.get(TOOLS+"node") == "remove" for p in permissions)
            self.assertEqual(blocked_internet, expected == "offline-preview")
            props = (root / "gradle.properties").read_text()
            entry = (root / "TMessagesProj/src/main/java/org/telegram/messenger/mitaska/MitaskaPhoneEntry.kt").read_text()
            self.assertNotIn("__SAMPLE__", entry)
            self.assertNotIn("__LIVE__", entry)
            if expected == "sample-test":
                self.assertIn("APP_PACKAGE=com.mitaska.client.lab\n", props)
                self.assertIn("APP_ID = 4;", buildvars.read_text())
                self.assertIn(FAKE_SAMPLE_HASH, buildvars.read_text())
                self.assertIn("private val sample = true", entry)
            else:
                self.assertNotIn(FAKE_SAMPLE_HASH, buildvars.read_text())
                self.assertIn("private val sample = false", entry)
                self.assertIn("APP_PACKAGE=com.mitaska.client\n", props)
                self.assertIn("APP_ID = " + ("0" if expected == "offline-preview" else "12345") + ";", buildvars.read_text())

    def test_offline(self):
        self.mode({}, "offline-preview")

    def test_sample(self):
        self.mode({"MITASKA_USE_UPSTREAM_SAMPLE":"1"}, "sample-test")

    def test_owner(self):
        self.mode({"MITASKA_TELEGRAM_API_ID":"12345", "MITASKA_TELEGRAM_API_HASH":"b"*32}, "network")

    def test_sample_and_owner_cannot_be_combined(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _, _, fixture = self.fixture(root)
            with patch.dict(os.environ, {"MITASKA_USE_UPSTREAM_SAMPLE":"1", "MITASKA_TELEGRAM_API_ID":"12345"}, clear=True), patch("configure_phone_build.subprocess.check_output", return_value=UPSTREAM):
                with self.assertRaises(SystemExit):
                    configure(root, fixture)
                self.assertFalse((root / "mitaska-build-mode.txt").exists())

if __name__ == "__main__":
    unittest.main()
