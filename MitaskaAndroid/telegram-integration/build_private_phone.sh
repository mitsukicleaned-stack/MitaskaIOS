#!/usr/bin/env bash
# Local-only build for the owner's developer identity. Never uploads an APK.
set -euo pipefail
umask 077

usage() {
  cat <<'EOF'
Usage: bash MitaskaAndroid/telegram-integration/build_private_phone.sh [--sample] PRIVATE_OUTPUT_DIRECTORY

Requires JDK 17, Gradle 8.10.2, Git, Python 3 and Android SDK 36,
build-tools 36.0.0, NDK 27.2.12479018, CMake 3.22.1.
Set MITASKA_TELEGRAM_API_ID and MITASKA_TELEGRAM_API_HASH privately
or enter them at the interactive prompts. Do not commit or share them.
Optional: MITASKA_CATALOGUE_ENDPOINT and MITASKA_CATALOGUE_PUBLIC_KEY.
--sample: retain Telegram's documented, limited sample identity from pinned upstream.
Use only for internal tests with a disposable test account; never publish.
The APK contains the application's Telegram identity. Do not publish it.
EOF
}

if [[ ${1:-} == --help ]]; then usage; exit 0; fi
sample=false
if [[ ${1:-} == --sample ]]; then sample=true; shift; fi
if [[ $# != 1 ]]; then usage >&2; exit 2; fi
if [[ ${GITHUB_ACTIONS:-} == true || ${CI:-} == true ]]; then
  echo "Private phone build must not run on public CI." >&2
  exit 2
fi
if [[ $sample == true ]]; then
  if [[ -n ${MITASKA_TELEGRAM_API_ID:-} || -n ${MITASKA_TELEGRAM_API_HASH:-} ]]; then
    echo "Unset owner identity before using --sample." >&2; exit 2
  fi
  export MITASKA_USE_UPSTREAM_SAMPLE=1
  mode=sample-test
  package=com.mitaska.client.lab.web
  apk_name=Mitaska-Lab-private-arm64-debug.apk
else
  export MITASKA_USE_UPSTREAM_SAMPLE=0
  mode=network
  package=com.mitaska.client.web
  apk_name=Mitaska-private-arm64-debug.apk
  if [[ -z ${MITASKA_TELEGRAM_API_ID:-} && -t 0 ]]; then
    read -r -p "Owner's Telegram API ID: " MITASKA_TELEGRAM_API_ID
  fi
  if [[ -z ${MITASKA_TELEGRAM_API_HASH:-} && -t 0 ]]; then
    read -r -s -p "Owner's Telegram API hash (hidden): " MITASKA_TELEGRAM_API_HASH
    printf '\n'
  fi
  if [[ ! ${MITASKA_TELEGRAM_API_ID:-} =~ ^[1-9][0-9]{0,9}$ || ! ${MITASKA_TELEGRAM_API_HASH:-} =~ ^[0-9a-fA-F]{32}$ ]]; then
    echo "A valid owner-issued API ID and hash are required before a network build." >&2
    exit 2
  fi
  export MITASKA_TELEGRAM_API_ID MITASKA_TELEGRAM_API_HASH
  
fi

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
project=$(cd "$here/.." && pwd)
for tool in git gradle java keytool python3; do command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 2; }; done
export ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
test -n "$ANDROID_HOME" || { echo "Set ANDROID_HOME or ANDROID_SDK_ROOT." >&2; exit 2; }
test -x "$ANDROID_HOME/build-tools/36.0.0/apksigner"
test -d "$ANDROID_HOME/platforms/android-36"
test -d "$ANDROID_HOME/ndk/27.2.12479018"
test -d "$ANDROID_HOME/cmake/3.22.1"

mkdir -p "$1"
output=$(cd "$1" && pwd)
repo=$(cd "$project/.." && pwd)
case "$output/" in "$repo/"*) echo "Output must be outside the Git repository." >&2; exit 2;; esac
dest=$(mktemp -d "$output/mitaska-private.XXXXXXXX")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Obtain the repeatable exact upstream source and native submodules.
git init "$work/upstream" >/dev/null
git -C "$work/upstream" remote add origin https://github.com/TelegramMessenger/Telegram-Android.git
git -C "$work/upstream" fetch --depth 1 origin 4a0740dc2a41e53bbb563eee9dafdcf3999bb8d7
git -C "$work/upstream" checkout --detach FETCH_HEAD
git -C "$work/upstream" submodule update --init --recursive --depth 1
gradle --no-daemon -p "$project" :core:test :core:jar

python3 "$here/prepare_upstream.py" "$work/upstream" "$project/core/build/libs/core.jar"
python3 "$here/configure_phone_build.py" "$work/upstream" "$project/test-stand/app/src/main/java/com/mitaska/teststand/MainActivity.kt"
test "$(cat "$work/upstream/mitaska-build-mode.txt")" = "$mode"

# The app's public identity is now in generated source; stop forwarding it to child processes.
unset MITASKA_TELEGRAM_API_ID MITASKA_TELEGRAM_API_HASH MITASKA_USE_UPSTREAM_SAMPLE

keytool -genkeypair -noprompt -storetype JKS -keyalg RSA -keysize 2048 -validity 3650 \
  -alias androidkey -storepass android -keypass android -dname "CN=Mitaska Internal Debug" \
  -keystore "$work/upstream/TMessagesProj/config/mitaska-debug.keystore"

(
  cd "$work/upstream/TMessagesProj/jni/prebuild"
  missing=false
  for lib in avutil avformat avcodec swresample swscale crypto ssl vpx dav1d opus tde2e tdutils tgrust sqlite; do
    test -s "lib/arm64-v8a/lib${lib}.a" || missing=true
  done
  if [[ $missing == true ]]; then ABIS=arm64-v8a JOBS=4 bash ./build_all.sh; fi
)
(cd "$work/upstream" && bash ./gradlew --no-daemon --max-workers=2 :TMessagesProj_AppStandalone:assembleAfatDebug)

mapfile -t apks < <(find "$work/upstream/TMessagesProj_AppStandalone/build/outputs" -name '*.apk' -type f)
test "${#apks[@]}" -eq 1
apk="$dest/$apk_name"
cp "${apks[0]}" "$apk"
chmod 600 "$apk"
"$ANDROID_HOME/build-tools/36.0.0/apksigner" verify --verbose "$apk"
"$ANDROID_HOME/build-tools/36.0.0/aapt" dump badging "$apk" | grep -F "package: name='$package'"
"$ANDROID_HOME/build-tools/36.0.0/aapt" dump permissions "$apk" | grep -F 'android.permission.INTERNET'
echo "Private test APK: $apk"
echo "Keep this file private. No server is deployed by this build."
