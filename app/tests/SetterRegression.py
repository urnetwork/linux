#!/usr/bin/env python3
"""Compile SdkHost's real setters, the ones the window calls on the main loop,
against a fake sdk.

They took mutex_ on the GTK main loop, which a command holds across its rpc to
the daemon (up to the 60 s rpc timeout, 150 s for a start under polkit), so
the window stopped until the command ended: the connect page's switches and
editors, the kill switch, the split rules and the inspector's quick actions,
favorites and excluded exit locations, the scroll reports, the provider
statistics' polling and the jwt refresh. SetterRegression.cpp makes each call
on a main loop while a command holds mutex_ (a barrier); each must answer, the
main loop's reads must answer what it wrote, and once the command ends the
writes must reach the fake device and local state in the order made, and the
editors' outcomes come back.

The negative control takes mutex_ first again in each setter and must be
caught.
"""
from pathlib import Path
import argparse
import os
import shlex
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('mutex',))
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'src/SdkHost.cpp').read_text()


def definition(signature):
    start = source.index(signature)
    return source[start:source.index('\n}\n', start) + 3]


def setter(name):
    # whatever it returns: the code before the fix answered some of them
    at = source.index(' SdkHost::' + name + '(')
    return definition(source[source.rindex('\n', 0, at) + 1:at + len(' SdkHost::' + name + '(')])


# the setters the window calls on the main loop, as SdkHost.cpp defines them
setters = {}
for name in ('SetPerformanceProfile',
             'SetBlockerEnabled',
             'SetAlwaysUseExtenders',
             'SetKillSwitch',
             'SetDnsResolverSettings',
             'SetDnsResolverSettingsIf',
             'SetTransportSettingsIf',
             'SetTransportSettings',
             'SetProviderTransportSettings',
             'SetProvideControlMode',
             'SetProvideShareLimits',
             'SetProvideExtender',
             'SetMeasurementsEnabled',
             'SetProvideExtenderPortMapping',
             'RefreshJwt',
             'AddBlockActionOverride',
             'AddHostBlockRule',
             'AddHostRouteRule',
             'SetBlockActionOverrideHosts',
             'RemoveBlockActionOverride',
             'SetFavoriteLocation',
             'SetExcludedExitLocation',
             'SetContractsAtTop',
             'SetDnsLookupsAtTop',
             'FilterLocations',
             'SetProviderStatusPolling',
             'SetProviderExtenderPolling',
             'SetVlessSettings',
             'SetControlDohUrls',
             'SetIngressCountryCode',
             'SetExtenderSettings',
             'BuildExtenderShare',
             'DecodeExtenderShare',
             'ImportExtenderShare',
             'ReportKeptAccountSignInNotice'):
    setters[name] = setter(name)
# the private extender's save, where it queues its write (the write itself is
# faked: it rebuilds the space)
space_saves_queued = 'VlessSaveDone' in (root / 'src/SdkHost.hpp').read_text()
if space_saves_queued:
    setters['SetPrivateExtender'] = setter('SetPrivateExtender')
# what they use: the command queue's RunCommand, the main loop's reads and
# keeps, and the getters an edit starts from
used = [definition('bool SdkHost::RunCommand('),
        definition('template <typename T>\nT SdkHost::ReadOnMain('),
        definition('template <typename T>\nvoid SdkHost::KeepOnMain('),
        definition('std::optional<urnet::BlockActionOverrideList> SdkHost::BlockActionOverrides('),
        definition('std::vector<urnet::ConnectLocation> SdkHost::FavoriteLocations('),
        definition('std::vector<urnet::ConnectLocation> SdkHost::ExcludedExitLocations('),
        definition('bool SdkHost::GetBlockerEnabled('),
        definition('bool SdkHost::GetAlwaysUseExtenders('),
        definition('std::string SdkHost::GetProvideControlMode('),
        definition('void SdkHost::RunWantedLocationFilterLocked('),
        definition('void SdkHost::ReportDnsLookupsAtTopLocked(')]
# where the code has them: the edits' helpers and the extender role's writes
queued = 'DnsSettingsWriteDone' in (root / 'src/SdkHost.hpp').read_text()
for signature in ('std::shared_ptr<urnet::ExtenderViewController> SdkHost::ExtenderController(',
                  'void SdkHost::EditBlockActionOverrides(',
                  'void SdkHost::SetProvideExtenderLocked(',
                  'void SdkHost::SetMeasurementsEnabledLocked(',
                  'void SdkHost::SetProvideExtenderPortMappingLocked('):
    if signature in source:
        used.append(definition(signature))

if args.negative_control == 'mutex':
    for name, body in setters.items():
        opening = body.index('{\n') + 2
        setters[name] = body[:opening] + '  ControlLock controlLock(mutex_);\n' + body[opening:]

fixture = (root / 'tests/SetterRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_METHODS@', '\n'.join(used + list(setters.values())))
with tempfile.TemporaryDirectory(prefix='urnetwork-setters-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    defines = (['-DUR_SETTERS_QUEUED'] if queued else []) + (
        ['-DUR_SPACE_SAVES_QUEUED'] if space_saves_queued else [])
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread', '-O0',
                    '-Wall', '-Wextra', '-Werror', *defines, '-I', str(root / 'src'), str(cpp),
                    str(root / 'src/ConnectCommandQueue.cpp'), '-o', str(exe)], check=True)
    result = subprocess.run([str(exe)], timeout=600, capture_output=True, text=True)
    print(result.stdout, end='')
    if args.negative_control == 'mutex':
        if 'waits on mutex_ while a command holds mutex_' not in result.stdout:
            raise SystemExit('negative control: the setters were not caught waiting on mutex_')
        waited = result.stdout.count('waits on mutex_ while a command holds mutex_')
        if waited < len(setters):
            raise SystemExit('negative control: only %d of %d setters were caught' % (waited, len(setters)))
        print('Negative control rejected: mutex')
    else:
        result.check_returncode()
