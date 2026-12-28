"""Correct stale bundled WebP import references for the x64 Ninja build."""
import pathlib, sys, re
for file in pathlib.Path(sys.argv[1]).rglob('*.ninja'):
    raw = file.read_bytes()
    fixed = re.sub(rb'(?i)(libwebp[/\\]out[/\\]release-static[/\\])x86([/\\]lib[/\\])', rb'\g<1>x64\2', raw)
    fixed = fixed.replace(b"zlib/Debug/zlibstaticd.lib", b"zlib/Debug/libzsd.lib").replace(b"zlib/Release/zlibstatic.lib", b"zlib/Release/libzs.lib")
    if fixed != raw:
        print("Adjusted WebP x64 path in",file)
        file.write_bytes(fixed)
