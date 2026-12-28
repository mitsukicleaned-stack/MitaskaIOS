"""Compile changed upstream translation units before the full native build.

This is an early failure diagnostic, not a substitute for the full Telegram
link/package job. Missing target names are reported; the normal build still runs.
"""
from pathlib import Path
import re
import subprocess
import sys


def patched_sources():
    program = Path(__file__).with_name('apply.py').read_text(encoding='utf8')
    return sorted(set(re.findall(r"^patch\('([^']+\.cpp)'", program, flags=re.MULTILINE)))


def select_targets(text, sources):
    wanted = {f'/sourcefiles/{source.lower()}.obj': source for source in sources}
    found = {}
    for line in text.splitlines():
        target, sep, rule = line.rpartition(': ')
        if not sep or 'CXX_COMPILER' not in rule.upper():
            continue
        normalized = target.replace('\\', '/').lower()
        for suffix, source in wanted.items():
            if normalized.endswith(suffix):
                # Prefer the exact Debug configuration, if available.
                if source not in found or '/debug/' in normalized:
                    found[source] = target
    return [found[s] for s in sources if s in found], [s for s in sources if s not in found]


def test():
    items, missing = select_targets(
        'Telegram/CMakeFiles/Telegram.dir/Debug/SourceFiles/core/application.cpp.obj: CXX_COMPILER__Telegram_Debug\n'
        'Telegram\\CMakeFiles\\Telegram.dir\\Debug\\SourceFiles\\history\\history.cpp.obj: CXX_COMPILER__Telegram_Debug\n'
        'unrelated.obj: phony\n', ['core/application.cpp', 'history/history.cpp', 'missing.cpp'])
    assert len(items) == 2 and missing == ['missing.cpp']
    assert 'core/application.cpp' in patched_sources()
    print('bridge selection test passed')


def main():
    if len(sys.argv) == 2 and sys.argv[1] == '--test':
        test(); return 0
    out = Path(sys.argv[1]).resolve()
    if not (out / 'build-Debug.ninja').exists():
        print('No Debug Ninja graph; full build will validate integration.'); return 0
    command = ['ninja', '-C', str(out), '-f', 'build-Debug.ninja']
    result = subprocess.run(command + ['-t', 'targets', 'all'], capture_output=True, text=True, errors='replace')
    if result.returncode:
        print('Unable to enumerate Ninja targets; full build will validate integration.'); return 0
    targets, missing = select_targets(result.stdout, patched_sources())
    print(f'Found {len(targets)} integration object targets; missing: {missing}', flush=True)
    if not targets:
        return 0
    return subprocess.call(command + ['-j', '3', '-k', '0'] + targets)


if __name__ == '__main__':
    raise SystemExit(main())
