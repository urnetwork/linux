#!/usr/bin/env python3
"""Compile SdkHost's real stored sign-in reads against a fake sdk.

The window reads the stored sign-in on the GTK main loop (ParseByJwt,
StoredByJwt: the account page, the earnings page, the balance store, the
upgrade sheet, the crypto invoice). The sdk's LocalState reads it from disk
under its auth lock, which every write holds through its sync to disk, so the
window stopped while a sign-in, a jwt refresh, a token renewal or a sign-out's
wipe was being written (factury crash/ios ROOT-CAUSES I2).
StoredSignInRegression.cpp makes each read on a main loop while a write holds
the auth lock: each must answer. Then, where the code has them, the stored
sign-in's reads and publication: a renewal shows at the next call, a sign-in
shows before anything is told, a listener is told after its read, and no read
asked before a sign-out, or between it and its wipe, shows after it.

The negative controls read on the main loop as before, or publish a read that
is not the newest, or one made while a sign-out holds the value, and must be
caught.
"""
from pathlib import Path
import argparse
import os
import shlex
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('inline-read', 'no-revision', 'no-hold'))
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'src/SdkHost.cpp').read_text()
header = (root / 'src/SdkHost.hpp').read_text()


def definition(signature):
    start = source.index(signature)
    return source[start:source.index('\n}\n', start) + 3]


# the main loop's reads and ReadOnMain, as SdkHost.cpp defines them
reads = {
    'ParseByJwt': definition('std::optional<urnet::ByJwt> SdkHost::ParseByJwt('),
    'StoredByJwt': definition('std::string SdkHost::StoredByJwt('),
}
used = [definition('template <typename T>\nT SdkHost::ReadOnMain(')]

# the stored sign-in's reads and publication, where the code has them
members = ''
stored = header.find('  struct StoredSignIn {')
if stored != -1:
    end = header.index('OrderedWorker storedSignInReader_;', stored)
    members = header[stored:end + len('OrderedWorker storedSignInReader_;')]
    for signature in ('SdkHost::StoredSignIn SdkHost::ReadStoredSignIn(',
                      'SdkHost::StoredSignInAsk SdkHost::AskStoredSignInLocked(',
                      'void SdkHost::PublishStoredSignIn(',
                      'SdkHost::StoredSignIn SdkHost::ReadStoredSignInNow(',
                      'void SdkHost::ReadStoredSignInOffMain(',
                      'SdkHost::StoredSignIn SdkHost::PublishedStoredSignIn(',
                      'SdkHost::StoredSignIn SdkHost::StoredSignInLocked(',
                      'void SdkHost::AdoptStoredSignInLocalStateLocked(',
                      'void SdkHost::HoldStoredSignIn(',
                      'void SdkHost::EndStoredSignInHold('):
        used.append(definition(signature))

if args.negative_control == 'inline-read':
    # the reads before: through ReadOnMain, from the LocalState
    reads['ParseByJwt'] = (
        'std::optional<urnet::ByJwt> SdkHost::ParseByJwt() {\n'
        '  return ReadOnMain<std::optional<urnet::ByJwt>>("ParseByJwt", [&]() -> std::optional<urnet::ByJwt> {\n'
        '    if (!localState_) return std::nullopt;\n'
        '    try { return localState_->parseByJwt(); } catch (const std::exception&) { return std::nullopt; }\n'
        '  });\n'
        '}\n')
    reads['StoredByJwt'] = (
        'std::string SdkHost::StoredByJwt() {\n'
        '  return ReadOnMain<std::string>("StoredByJwt", [&]() -> std::string {\n'
        '    if (!localState_) return std::string();\n'
        '    try { return localState_->getByJwt(); } catch (const std::exception&) { return std::string(); }\n'
        '  });\n'
        '}\n')
actual = '\n'.join(used + list(reads.values()))
if args.negative_control == 'no-revision':
    line = '  if (ask.revision <= storedSignInShownRevision_) return;\n'
    if line not in actual:
        raise SystemExit('PublishStoredSignIn no longer checks the revision as this control expects')
    actual = actual.replace(line, '')
if args.negative_control == 'no-hold':
    line = '  if (storedSignInHeld_ && !wipe) return;\n'
    if line not in actual:
        raise SystemExit('PublishStoredSignIn no longer checks the hold as this control expects')
    actual = actual.replace(line, '')

fixture = (root / 'tests/StoredSignInRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_MEMBERS@', members)
fixture = fixture.replace('// @ACTUAL_METHODS@', actual)
defines = ['-DUR_STORED_SIGN_IN'] if members else []
with tempfile.TemporaryDirectory(prefix='urnetwork-stored-sign-in-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread', '-O0',
                    '-Wall', '-Wextra', '-Werror', *defines, '-I', str(root / 'src'), str(cpp),
                    str(root / 'src/ConnectCommandQueue.cpp'), '-o', str(exe)], check=True)
    result = subprocess.run([str(exe)], timeout=180, capture_output=True, text=True)
    print(result.stdout, end='')
    if args.negative_control == 'inline-read':
        for name in reads:
            if name + ': waits on the sdk\'s auth lock while a write holds it' not in result.stdout:
                raise SystemExit('negative control: ' + name + ' was not caught waiting on the auth lock')
        print('Negative control rejected: inline-read')
    elif args.negative_control == 'no-revision':
        if 'an older read shows over a newer one' not in result.stdout:
            raise SystemExit('negative control: the older read was not caught')
        print('Negative control rejected: no-revision')
    elif args.negative_control == 'no-hold':
        if 'a read asked between the sign-out and its wipe shows the account that left' not in result.stdout:
            raise SystemExit('negative control: the read during the sign-out was not caught')
        print('Negative control rejected: no-hold')
    else:
        result.check_returncode()
