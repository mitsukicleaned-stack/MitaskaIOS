"""Prepare a disposable, pinned upstream checkout for a compile-only overlay test.

Does not modify the user's repository, supply credentials, or build a distributable APK.
"""
from pathlib import Path
import argparse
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
    destination.mkdir(parents=True)
    lib.parent.mkdir(parents=True, exist_ok=True)
    for source in sorted(OVERLAY.glob("*.kt")):
        shutil.copy2(source, destination / source.name)
    shutil.copy2(jar, lib)
    build.write_text(original + "\n" + DEPENDENCIES, encoding="utf-8")
    print("Mitaska compile-only overlay prepared at pinned revision.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("checkout", type=Path)
    parser.add_argument("core_jar", type=Path)
    args = parser.parse_args()
    prepare(args.checkout.resolve(), args.core_jar.resolve())
