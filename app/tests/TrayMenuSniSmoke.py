#!/usr/bin/env python3
"""Drive the real tray (src/Tray.cpp) over D-Bus as a desktop's tray host does.

TrayMenuSniSmoke.cpp holds a private message bus, a StatusNotifierWatcher, two tray
hosts and urnw::Tray in one process, with SdkHost's side scripted. It registers the
icon, opens the network menu, reads its order, clicks its rows and closes it. The
tray's sources are copied into a scratch directory and compiled with the fixture;
each negative control removes one guard from that copy and must be caught by a check.

Needs only GIO and nlohmann_json (no GTK, no display, no session bus). With
--session-bus the fixture runs on DBUS_SESSION_BUS_ADDRESS instead of its own bus
(dbus-run-session -- python3 TrayMenuSniSmoke.py --session-bus).

Exit 77 (skipped) when gio-2.0 or nlohmann_json is not installed.
"""
from pathlib import Path
import argparse
import os
import shlex
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control',
                    choices=('sender-guard', 'shown-guard', 'submenu-close', 'offline-header',
                             'stale-session', 'closed-read', 'stale-thread'))
parser.add_argument('--session-bus', action='store_true',
                    help='run on DBUS_SESSION_BUS_ADDRESS rather than the fixture\'s own bus')
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'src'


def skip(why):
    print('SKIP:', why, flush=True)
    sys.exit(77)


def once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


sources = {name: (src / name).read_text()
           for name in ('Tray.cpp', 'Tray.hpp', 'TrayNetworkMenu.hpp', 'NetworkMenuPresentation.hpp', 'NetworkMenuProgress.hpp', 'NetworkProgramPage.hpp', 'NetworkThreadPage.hpp')}
control = args.negative_control
if control == 'sender-guard':
    # a click from any host copies
    sources['Tray.cpp'] = once(
        sources['Tray.cpp'],
        'const bool opener = sender && network_menu_epoch_ && network_menu_sender_ == sender;',
        'const bool opener = sender && network_menu_epoch_;')
if control == 'shown-guard':
    # a row copies whether or not its host was shown it
    sources['TrayNetworkMenu.hpp'] = once(
        sources['TrayNetworkMenu.hpp'],
        'if (!row || !row->displayed || !row->Copyable()) return std::nullopt;',
        'if (!row || !row->Copyable()) return std::nullopt;')
if control == 'submenu-close':
    # closing a submenu closes the menu even while the root stays open
    sources['Tray.cpp'] = once(sources['Tray.cpp'],
                               '(id == 0 || ((id == kIdDevices || id == kIdListeners || id == kIdPrograms) && !root_menu_open_))',
                               '(id == 0 || id == kIdDevices || id == kIdListeners || id == kIdPrograms)')
if control == 'offline-header':
    # the offline devices run on from the online ones
    sources['NetworkMenuPresentation.hpp'] = once(sources['NetworkMenuPresentation.hpp'],
                                                  'if (!peer.online && !offlineHeader) {',
                                                  'if (!peer.online && !offlineHeader && false) {')
if control == 'stale-thread':
    sources['NetworkMenuPresentation.hpp'] = once(
        sources['NetworkMenuPresentation.hpp'],
        'programId == other.programId && threadVersion == other.threadVersion;',
        'programId == other.programId;')
if control == 'stale-session':
    # a session that is no longer signed in keeps its devices
    sources['Tray.cpp'] = once(sources['Tray.cpp'],
                               'if (network_menu_epoch_ && network_menu_auth_current &&',
                               'if (false && network_menu_epoch_ && network_menu_auth_current &&')
if control == 'closed-read':
    # the rows are read while the menu is closed
    sources['Tray.cpp'] = once(sources['Tray.cpp'],
                               'if (!network_menu_open_ || !network_menu_epoch_ || !network_menu) return;',
                               'if (!network_menu_epoch_ || !network_menu) return;')

if subprocess.run(['pkg-config', '--exists', 'gio-2.0', 'nlohmann_json']).returncode:
    skip('gio-2.0 or nlohmann_json is not installed')


def pkg_config(*flags):
    return shlex.split(subprocess.check_output(['pkg-config', *flags, 'gio-2.0', 'nlohmann_json'],
                                               text=True))


# short names: a unix socket's path is at most 103 bytes on macOS
with tempfile.TemporaryDirectory(prefix='tray-sni-') as temp:
    scratch = Path(temp)
    copied = scratch / 'src'
    copied.mkdir()
    for name, text in sources.items():
        (copied / name).write_text(text)
    home = scratch / 'home'
    home.mkdir()
    bus_dir = scratch / 'b'
    bus_dir.mkdir()
    exe = scratch / 'tray-menu-sni-smoke'
    # the copies first, so the tray's own quoted includes find the patched ones
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-O0', '-Wall',
                    '-Wextra', '-I', str(copied), '-I', str(src), *pkg_config('--cflags'),
                    str(root / 'tests' / 'TrayMenuSniSmoke.cpp'), str(copied / 'Tray.cpp'),
                    *pkg_config('--libs'), '-o', str(exe)], check=True)
    # English whatever the runner's locale: the checks read the source strings.
    # The fixture's own home: nothing it runs reads or writes the runner's.
    env = dict(os.environ, LANGUAGE='en', LC_ALL='C', HOME=str(home), TMPDIR=temp,
               XDG_RUNTIME_DIR=temp, XDG_DATA_DIRS='', XDG_DATA_HOME=str(home))
    command = [str(exe)]
    if args.session_bus:
        command.append('--session-bus')
    else:
        env.pop('DBUS_SESSION_BUS_ADDRESS', None)
        command += ['--bus-dir', str(bus_dir)]
    result = subprocess.run(command, timeout=240, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, errors='replace')
    sys.stdout.write(result.stdout)
    sys.stdout.flush()
    if control:
        # A control counts only when a check catches it; a crash alone proves nothing.
        if result.returncode == 0 or '\nFAIL: ' not in '\n' + result.stdout:
            raise SystemExit('negative control was not caught by a check (exit %d)'
                             % result.returncode)
        print('Negative control rejected:', control)
    else:
        result.check_returncode()
