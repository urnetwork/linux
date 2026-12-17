#!/usr/bin/env python3
"""Compile SdkHost's real low-data warning decisions against a fake sdk.

The balance store asks the low-data warning's two decisions on the GTK main
loop after every balance it loads. The sdk decides and stores both under the
LocalState's auth lock (sdk low_data_warning.go, writeSignedIn), which every
write of the stored sign-in holds through its sync to disk, so the window
waited out such a write there (factury crash/ios ROOT-CAUSES I2).
LowDataWarningRegression.cpp makes the store's ask on a main loop while a
write holds the auth lock: it must answer. Then the decisions must come in the
order asked, the warning before its end for each balance, and their answers
back on the main loop in that order.

The negative controls decide on the caller's thread, or ask the end before the
warning, and must be caught.
"""
from pathlib import Path
import argparse
import os
import shlex
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('inline', 'ended-first'))
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'src/SdkHost.cpp').read_text()
header = (root / 'src/SdkHost.hpp').read_text()


def definition(signature):
    start = source.index(signature)
    return source[start:source.index('\n}\n', start) + 3]


# the decisions, and where the code has it, the store's ask
used = [definition('std::optional<urnet::LowDataWarning> SdkHost::LowDataWarningForBalance('),
        definition('bool SdkHost::LowDataWarningEndedForBalance(')]
decided = 'void DecideLowDataWarning(' in header
if decided:
    used.append(definition('void SdkHost::DecideLowDataWarning('))
actual = '\n'.join(used)

if args.negative_control == 'inline':
    if not decided:
        raise SystemExit('the code decides on the caller\'s thread already')
    # the decisions on the caller's thread, as the balance store made them
    start = actual.index('void SdkHost::DecideLowDataWarning(')
    actual = actual[:start] + (
        'void SdkHost::DecideLowDataWarning(urnet::SubscriptionBalanceResult result,\n'
        '                                   LowDataWarningDecided done) {\n'
        '  std::shared_ptr<urnet::LocalState> localState;\n'
        '  {\n'
        '    std::scoped_lock lock(storedSignInMutex_);\n'
        '    localState = storedSignInLocalState_;\n'
        '  }\n'
        '  std::optional<urnet::LowDataWarning> warning;\n'
        '  bool ended = false;\n'
        '  if (localState) {\n'
        '    warning = LowDataWarningForBalance(*localState, result);\n'
        '    ended = LowDataWarningEndedForBalance(*localState, result);\n'
        '  }\n'
        '  if (done) done(warning, ended);\n'
        '}\n')
if args.negative_control == 'ended-first':
    asked = ('      warning = LowDataWarningForBalance(*localState, result);\n'
             '      ended = LowDataWarningEndedForBalance(*localState, result);\n')
    if asked not in actual:
        raise SystemExit('DecideLowDataWarning no longer asks as this control expects')
    actual = actual.replace(asked, (
        '      ended = LowDataWarningEndedForBalance(*localState, result);\n'
        '      warning = LowDataWarningForBalance(*localState, result);\n'))

fixture = (root / 'tests/LowDataWarningRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_METHODS@', actual)
defines = ['-DUR_LOW_DATA_DECIDED'] if decided else []
with tempfile.TemporaryDirectory(prefix='urnetwork-low-data-warning-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread', '-O0',
                    '-Wall', '-Wextra', '-Werror', *defines, '-I', str(root / 'src'), str(cpp),
                    str(root / 'src/ConnectCommandQueue.cpp'), '-o', str(exe)], check=True)
    result = subprocess.run([str(exe)], timeout=180, capture_output=True, text=True)
    print(result.stdout, end='')
    if args.negative_control == 'inline':
        if "the low data warning ask: waits on the sdk's auth lock while a write holds it" \
                not in result.stdout:
            raise SystemExit('negative control: the decision on the caller\'s thread was not caught')
        print('Negative control rejected: inline')
    elif args.negative_control == 'ended-first':
        if 'the decisions did not come in the order asked' not in result.stdout:
            raise SystemExit('negative control: the end asked before the warning was not caught')
        print('Negative control rejected: ended-first')
    else:
        result.check_returncode()
