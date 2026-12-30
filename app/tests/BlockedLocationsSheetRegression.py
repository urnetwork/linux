#!/usr/bin/env python3
"""Run the actual Blocked locations sheet, its two doors and the window's wiring on GTK 4.

The sheet, its helpers, the Settings row, the Network page's door, the window's sheet
guard and its auth handler are cut from the sources into
BlockedLocationsSheetRegression.cpp and compiled with the real Ui, PaneKit, UrMotion and ThemeHost
against gtkmm. The SDK's types and its C++ wrapper come from its generated header; the
BlockedLocationsViewController's C entry points under it are scripted. Each negative
control removes one guard and must be caught.

Exit 77 (skipped) when gtkmm or the SDK header is missing, or GTK opens no display.
"""
from pathlib import Path
import argparse
import os
import re
import shlex
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('stale-reply', 'auth-turnover', 'window-guard'))
parser.add_argument('--sdk-include', help='the directory holding the vendored urnetwork_sdk.hpp')
parser.add_argument('--cxxflag', action='append', default=[],
                    help="a compiler flag the build gives the SDK header (meson's sdk_warn_args)")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'src'


def skip(why):
    print('SKIP:', why, flush=True)
    sys.exit(77)


def definition(text, signature, closing='\n}\n'):
    """A definition from its signature to its closing brace in column 0."""
    assert text.count(signature) == 1, signature
    start = text.index(signature)
    return text[start:text.index(closing, start) + len(closing)]


def piece(text, first, last, within):
    """The text from first through last, which must lie inside the definition within."""
    assert text.count(first) == 1, first
    start = text.index(first)
    end = text.index(last, start) + len(last)
    outer = text.index(within)
    assert outer < start and end <= text.index('\n}\n', outer), (first, within)
    return text[start:end]


def once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


settings = (src / 'SettingsPage.cpp').read_text()
settings_header = (src / 'SettingsPage.hpp').read_text()
network = (src / 'NetworkPage.cpp').read_text()
window = (src / 'MainWindow.cpp').read_text()

parts = {
    'FIELD_STATE': re.search(r'^enum class SettingsFieldState \{[^}]*\};$', settings_header,
                             re.M).group(0),
    'SHEET_HELPERS': '\n'.join(
        [re.search(r'^constexpr int %s = .*$' % name, settings, re.M).group(0)
         for name in ('kRowTall', 'kSheetBlocked', 'kCountryScrollMax')] +
        [definition(settings, signature)
         for signature in ('void SetToned(', 'void ApplyFieldState(')]),
    'SHEET': definition(settings, 'class SettingsBlockedLocationsSheet : public Gtk::Window {',
                        '\n};\n'),
    'SETTINGS_ROW': piece(settings, '  auto blockedRow =', 'host.append(*blockedRow.root);',
                          'void SettingsPage::BuildConnectionsSection('),
    'SETTINGS_METHODS': ''.join(
        definition(settings, signature)
        for signature in ('SettingsPage::~SettingsPage()', 'Gtk::Window* SettingsPage::RootWindow()',
                          'void SettingsPage::ShowBlockedLocationsSheet()',
                          'void SettingsPage::OpenBlockedLocationsSheet()',
                          'void SettingsPage::SetBlockedLocationsAuthEpoch(')),
    'NETWORK_DOOR': piece(network, '  auto door = kit::MakePaneTwoLineRowButton(',
                          'detailHost_->append(*door.root);', 'void NetworkPage::RenderDetail()'),
    'WINDOW_WIRING': piece(window, '  settingsPage_->sheet_open = [this]',
                           'settingsPage_->ShowBlockedLocationsSheet();\n  };',
                           'void MainWindow::BuildHome()'),
    'WINDOW_AUTH': piece(window, '  host_.SetAuthStateHandler(', '\n  });',
                         'MainWindow::MainWindow(SdkHost& host)'),
    'WINDOW_TELL': definition(window, 'void MainWindow::TellSidecarSignIn('),
}
if args.negative_control == 'stale-reply':
    parts['SHEET'] = once(parts['SHEET'], 'if (*epoch != seen || !CanUseSession()) return;',
                          'if (!CanUseSession()) return;')
if args.negative_control == 'auth-turnover':
    parts['WINDOW_AUTH'] = once(parts['WINDOW_AUTH'],
                                'if (settingsPage_) settingsPage_->SetBlockedLocationsAuthEpoch(epoch);',
                                '')
if args.negative_control == 'window-guard':
    parts['WINDOW_WIRING'] = once(parts['WINDOW_WIRING'],
                                  'settingsPage_->sheet_open = [this] { return sheetOpen_; };', '')
fixture = (root / 'tests/BlockedLocationsSheetRegression.cpp').read_text()
for name, text in parts.items():
    fixture = once(fixture, '// @%s@\n' % name, text + '\n')

if subprocess.run(['pkg-config', '--exists', 'gtkmm-4.0', 'libadwaita-1', 'nlohmann_json']).returncode:
    skip('gtkmm-4.0, libadwaita-1 or nlohmann_json is not installed')
if args.sdk_include:
    sdk_include = Path(args.sdk_include)
    if not (sdk_include / 'urnetwork_sdk.hpp').is_file():
        raise SystemExit('no urnetwork_sdk.hpp in %s' % sdk_include)
else:
    sdk_include = next((path for path in sorted((root / 'third_party' / 'urnetwork-sdk').glob('*'))
                        if (path / 'urnetwork_sdk.hpp').is_file()), None)
    if sdk_include is None:
        skip('no vendored urnetwork_sdk.hpp (scripts/fetch-deps.sh vendors it)')


def pkg_config(*flags):
    return shlex.split(subprocess.check_output(
        ['pkg-config', *flags, 'gtkmm-4.0', 'libadwaita-1', 'nlohmann_json'], text=True))


with tempfile.TemporaryDirectory(prefix='urnetwork-blocked-locations-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread', '-O0',
                    *args.cxxflag, '-I', str(src), '-isystem', str(sdk_include),
                    *pkg_config('--cflags'),
                    str(cpp), str(src / 'Ui.cpp'), str(src / 'PaneKit.cpp'), str(src / 'UrMotion.cpp'),
                    str(src / 'ThemeHost.cpp'),
                    *pkg_config('--libs'), '-o', str(exe)], check=True)
    # English whatever the runner's locale: the checks read the source strings.
    env = dict(os.environ, LANGUAGE='en', LC_ALL='C')
    result = subprocess.run([str(exe)], timeout=120, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, errors='replace')
    sys.stdout.write(result.stdout)
    sys.stdout.flush()
    if result.returncode == 77:
        skip('GTK could not open a display')
    if args.negative_control:
        # A control counts only when a check catches it; a crash alone proves nothing.
        if result.returncode == 0 or '\nFAIL: ' not in '\n' + result.stdout:
            raise SystemExit('negative control was not caught by a check (exit %d)'
                             % result.returncode)
        print('Negative control rejected:', args.negative_control)
    else:
        result.check_returncode()
