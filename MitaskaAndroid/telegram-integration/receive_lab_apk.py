"""Recover an owner-only Mitaska Lab APK from the authenticated encrypted artifact.

The recipient private key is never part of GitHub. Supply it only on a private
machine. Use only an artifact from the verified Mitaska encrypted build run.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile

MAX_SIZE = 250 * 1024 * 1024
CIPHER = "Mitaska-Lab.apk.cms"
CHECKSUM = "APK-SHA256SUMS"


def receive(archive: Path, certificate: Path, private_key: Path, out: Path):
    if out.exists():
        raise SystemExit("Refusing to overwrite an existing APK")
    if not out.parent.is_dir():
        raise SystemExit("Create the private output directory first")
    with tempfile.TemporaryDirectory(dir=out.parent) as directory:
        work = Path(directory)
        encrypted = work / CIPHER
        decrypted = work / "Mitaska-Lab.apk"
        with zipfile.ZipFile(archive) as z:
            if sorted(z.namelist()) != sorted([CIPHER, CHECKSUM]):
                raise SystemExit("Unexpected delivery archive entries")
            if not 0 < z.getinfo(CIPHER).file_size <= MAX_SIZE or z.getinfo(CHECKSUM).file_size > 200:
                raise SystemExit("Invalid delivery archive size")
            match = re.fullmatch(r"([0-9a-f]{64})  Mitaska-Lab\.apk\n?", z.read(CHECKSUM).decode("ascii"))
            if match is None:
                raise SystemExit("Invalid APK digest record")
            with z.open(CIPHER) as src, encrypted.open("wb") as dst:
                while block := src.read(1024 * 1024):
                    dst.write(block)
        subprocess.run(["openssl", "cms", "-decrypt", "-binary", "-inform", "DER",
                        "-in", str(encrypted), "-recip", str(certificate), "-inkey", str(private_key),
                        "-out", str(decrypted)], check=True, timeout=180)
        with decrypted.open("rb") as apk_bytes:
            digest = hashlib.file_digest(apk_bytes, "sha256").hexdigest()
        if digest != match.group(1):
            raise SystemExit("APK digest mismatch")
        with zipfile.ZipFile(decrypted) as apk:
            files = apk.namelist()
            if "AndroidManifest.xml" not in files or "classes.dex" not in files:
                raise SystemExit("Decrypted file is not an Android APK")
            if not any(n.startswith("lib/arm64-v8a/") and "libtmessages" in n for n in files):
                raise SystemExit("Expected ARM64 Telegram native libraries are missing")
        decrypted.chmod(0o600)
        os.link(decrypted, out)  # atomic, refuses an existing destination
        print("Private APK recovered; SHA-256:", digest)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("archive", type=Path)
    p.add_argument("certificate", type=Path)
    p.add_argument("private_key", type=Path)
    p.add_argument("output", type=Path)
    a = p.parse_args()
    receive(a.archive, a.certificate, a.private_key, a.output)
