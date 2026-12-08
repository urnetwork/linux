#!/usr/bin/env python3
"""Compile the provider-locations sheet's real SdkHost calls against a fake sdk.

The sheet makes them on the GTK main loop: the selection read back, a row tap,
the globe's wheel, a row's remove, and the sdk's "Stay on this exit" on a row,
the location a stay connects to and the current location's pinned extender
(connect EXTENDER.md K10), read on every refresh. The tap, the wheel and the
remove took mutex_, which a command holds across its rpc to the daemon, so the
window stopped until the command ended, and the remove also waited there for
its own rpc. ProviderSheetRegression.cpp makes each call while a command holds
mutex_, and the remove while the daemon holds its answer; each must answer, and
the effects must keep the order the calls were made. The negative controls take
mutex_ first again in each call, or make the remove's rpc on the main loop, and
must be caught.
"""
from pathlib import Path
import argparse
import os
import re
import shlex
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('mutex', 'inline-remove'))
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'src/SdkHost.cpp').read_text()
header = (root / 'src/SdkHost.hpp').read_text()


def definition(signature):
    start = source.index(signature)
    return source[start:source.index('\n}\n', start) + 3]


# the sheet's calls, the queue's command and the main loop's read, as
# SdkHost.cpp defines them
calls = {
    'RemoveConnectedProvider': definition('void SdkHost::RemoveConnectedProvider('),
    'SelectedProviderClientId': definition('std::string SdkHost::SelectedProviderClientId('),
    'SetSelectedProviderClientId': definition('void SdkHost::SetSelectedProviderClientId('),
    'StepProviderSelection': definition('void SdkHost::StepProviderSelection('),
    'StayOnExitOf': definition('std::optional<urnet::StayOnExit> SdkHost::StayOnExitOf('),
    'StayOnExitLocation': definition(
        'std::optional<urnet::ConnectLocation> SdkHost::StayOnExitLocation('),
    'StayingExtenderIp': definition('std::string SdkHost::StayingExtenderIp('),
}
used = [definition('bool SdkHost::RunCommand('),
        definition('template <typename T>\nT SdkHost::ReadOnMain(')]
accessor = 'std::shared_ptr<urnet::ProviderLocationsViewController> SdkHost::ProviderLocationsController('
if accessor in source:
    used.append(definition(accessor))
member = re.search(
    r'std::(?:optional|shared_ptr)<urnet::ProviderLocationsViewController> providerLocationsVc_;', header)
if member is None:
    raise SystemExit('SdkHost.hpp no longer declares the provider-locations view controller')

if args.negative_control == 'mutex':
    for name, body in calls.items():
        opening = body.index('{\n') + 2
        calls[name] = body[:opening] + '  std::scoped_lock controlLock(mutex_);\n' + body[opening:]
if args.negative_control == 'inline-remove':
    calls['RemoveConnectedProvider'] = (
        'void SdkHost::RemoveConnectedProvider(const std::string& clientId) {\n'
        '  if (providerLocationsVc_) providerLocationsVc_->removeProvider(clientId);\n'
        '}\n')

fixture = (root / 'tests/ProviderSheetRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_MEMBERS@', member.group(0))
fixture = fixture.replace('// @ACTUAL_METHODS@', '\n'.join(used + list(calls.values())))
with tempfile.TemporaryDirectory(prefix='urnetwork-provider-sheet-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread', '-O0',
                    '-Wall', '-Wextra', '-Werror', '-I', str(root / 'src'), str(cpp),
                    str(root / 'src/ConnectCommandQueue.cpp'), '-o', str(exe)], check=True)
    result = subprocess.run([str(exe)], timeout=180, capture_output=True, text=True)
    print(result.stdout, end='')
    if args.negative_control == 'mutex':
        for name in calls:
            if name + ': waits on mutex_ while a command holds mutex_' not in result.stdout:
                raise SystemExit('negative control: ' + name + ' was not caught waiting on mutex_')
        print('Negative control rejected: mutex')
    elif args.negative_control == 'inline-remove':
        if ("RemoveConnectedProvider: waits on the daemon's answer to its removal while the daemon "
                "holds the removal's answer") not in result.stdout:
            raise SystemExit('negative control: the remove on the main loop was not caught waiting')
        print('Negative control rejected: inline-remove')
    else:
        result.check_returncode()
