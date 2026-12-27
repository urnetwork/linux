#!/usr/bin/env python3
"""Fast auth, wallet, payment, display and localization checks, without GTK/SDK."""
from pathlib import Path
import os
import re
import shlex
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]


def run(label, command):
    print(f'Linux preflight: {label}', flush=True)
    subprocess.run(command, check=True, timeout=300)


def tests_without_limit(source):
    """The meson tests that name no timeout. meson then stops them after 30 s,
    which a loaded or an emulated builder needs for a test that compiles."""
    names = []
    for start in re.finditer(r"^[ ]*test\('([^']+)'", source, re.MULTILINE):
        call = re.sub(r"'[^']*'", "''", source[start.start():])
        depth, end = 0, 0
        for end, character in enumerate(call):
            depth += {'(': 1, ')': -1}.get(character, 0)
            if character == ')' and depth == 0:
                break
        if not re.search(r'\btimeout\s*:', call[:end]):
            names.append(start.group(1))
    return names


print('Linux preflight: every meson test names its time limit', flush=True)
unlimited = tests_without_limit((root / 'meson.build').read_text(encoding='utf-8'))
if unlimited:
    sys.exit('meson.build: no timeout, so 30 s, for ' + ', '.join(unlimited))

for control in (None, 'epoch', 'async-logout'):
    command = [sys.executable, '-B', str(root / 'tests/AuthSessionRegression.py')]
    if control:
        command += ['--negative-control', control]
    run('auth/session ' + (control or 'regression'), command)

with tempfile.TemporaryDirectory(prefix='urnetwork-linux-preflight-') as temp:
    executable = Path(temp) / 'ui-wiring'
    run('compile wallet, payment, display, localization, data-plan alert and launcher checks', [
        *shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17',
        '-I', str(root / 'src'), f'-DUR_SRC_DIR="{root / "src"}"',
        str(root / 'tests/main.cpp'), str(root / 'tests/CryptoPayWiringTest.cpp'),
        str(root / 'tests/DisplayTextTest.cpp'), str(root / 'tests/CatalogLookupTest.cpp'),
        str(root / 'tests/ExtenderSharePresentationTest.cpp'),
        str(root / 'tests/SolanaBridgeErrorTest.cpp'), str(root / 'tests/BittensorWalletFlowTest.cpp'),
        str(root / 'tests/DataPlanAlertsTest.cpp'),
        # nothing the GUI starts outside itself goes around the one launcher
        str(root / 'tests/ExternalLaunchTest.cpp'),
        '-o', str(executable),
    ])
    run('wallet, payment, display, localization, data-plan alert and launcher checks',
        [str(executable)])

    # Connected traffic is held until a provider is available (owner rule
    # 2026-12-16; connect/CODESTYLE.md): the watch's hold, the start's
    # destination and the app's held line, and their daemon and GUI call sites.
    # The pure half reads the control protocol, so it needs nlohmann's header:
    # pkg-config's flags when it knows them, the compiler's default paths
    # otherwise (where distributions install it).
    hold = Path(temp) / 'hold-traffic'
    try:
        json_flags = shlex.split(subprocess.run(
            ['pkg-config', '--cflags', 'nlohmann_json'], check=True, capture_output=True,
            text=True, timeout=30).stdout)
    except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
        json_flags = []
    run('compile hold-traffic checks', [
        *shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17',
        '-I', str(root / 'src'), *json_flags, f'-DUR_SRC_DIR="{root / "src"}"',
        str(root / 'tests/main.cpp'), str(root / 'tests/HoldTrafficTest.cpp'),
        str(root / 'tests/HoldTrafficWiringTest.cpp'),
        # the armed floor's permits for the daemon's own provider traffic, read
        # from the pure ruleset builder
        str(root / 'tests/HoldTrafficRulesetTest.cpp'), str(root / 'src/NftRuleset.cpp'),
        # held from the press (2026-12-18): every connect floored, the start
        # gate's hold, a failed start by the kill switch, and their call sites
        str(root / 'tests/ConnectStartHoldTest.cpp'),
        # a connect in flight shows as Connecting, never the kill switch armed
        str(root / 'tests/ConnectingStatusTest.cpp'),
        '-o', str(hold),
    ])
    run('hold-traffic checks', [str(hold)])
