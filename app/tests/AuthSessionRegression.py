#!/usr/bin/env python3
"""Compile real auth/logout methods against deterministic external boundaries."""
from pathlib import Path
import argparse
import os
import shlex
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--negative-control', choices=('epoch', 'async-logout', 'unread-sign-in', 'unnoted-sign-in'))
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
source = (root / 'src/SdkHost.cpp').read_text()
methods = []
for name in ('CaptureAuthEpoch', 'NoteApiError', 'StartLogin', 'LoginWithPassword', 'LoginWithCode',
             'LoginWithSeedphrase', 'VerifyCode', 'CreateNetwork', 'CreateNetworkWithPendingSso',
             'FinishCreateNetworkWithWallet', 'CreateInstantAccount',
             'ConfirmInstantAccount', 'HandleNetworkCreateResult', 'AuthLoginWithSso',
             'AuthLoginWithWallet', 'TeamRequired', 'RegisterOwnSignIn', 'RegisterNetworkClient',
             'FinishNetworkClientRegistration',
             'NoteAbandonedClient', 'RemoveAbandonedClientLocked', 'ServerSignOutLocked',
             'HasRefusedSignIn', 'RetryRefusedSignIn', 'HasPendingClientStep', 'RetryClientStep',
             'HasPendingSignUp', 'RetryPendingSignUp', 'SaveSignIn', 'CanFinishSigningIn',
             'FinishSigningIn', 'KeepAccountSignIn', 'SendSignUp', 'SignUpSettings', 'PendingSignUpDecision',
             'DropPendingSignUp', 'DiscoverPendingSignUp', 'WaitingInstantSignUp',
             'Logout', 'LogoutNow', 'NetworkServerChangeAllowed', 'NoteSignIn',
             'LastSignInNetworkId', 'StoredClaimsJwt'):
    result_type = {
        'CaptureAuthEpoch': 'uint64_t', 'TeamRequired': 'AuthResult',
        'NetworkServerChangeAllowed': 'bool', 'HasRefusedSignIn': 'bool', 'HasPendingClientStep': 'bool',
        'HasPendingSignUp': 'bool', 'CanFinishSigningIn': 'bool',
        'SignUpSettings': 'signup::Settings', 'PendingSignUpDecision': 'signup::Decision',
        'WaitingInstantSignUp': 'std::optional<SdkHost::PendingInstantSignUp>',
        'LastSignInNetworkId': 'std::string', 'StoredClaimsJwt': 'std::string',
    }.get(name, 'void')
    start = source.index(result_type + ' SdkHost::' + name + '(')
    end = source.index('\n}\n', start) + 3
    methods.append(source[start:end])
start = source.index('std::string NormalizeSeedphrase(')
methods.insert(0, source[start:source.index('\n}\n', start) + 3])
# the sign-in failures' words, by the sdk's rule (SignInErrorText)
for signature in ('AuthResult SignInCallErrored(', 'AuthResult SignInRefused(', 'AuthResult SignInCallFailed('):
    start = source.index(signature)
    methods.insert(0, source[start:source.index('\n}\n', start) + 3])
start = source.index('client_limit::Prompt ToClientLimitPrompt(const std::string&')
end = source.index('\n}\n', source.index('client_limit::Prompt ToClientLimitPrompt(const std::optional', start)) + 3
methods.insert(0, source[start:end])
start = source.index('constexpr auto kServerSignOutWait =')
end = source.index('\n}  // namespace', start)
methods.insert(0, source[start:end])
# The actual policy is exercised below; pin it before the space/SDK can change.
space_start = source.index('bool SdkHost::ApplyNetworkServer(')
space_body = source[space_start:source.index('\n}\n', space_start)]
assert space_body.index('if (!NetworkServerChangeAllowed()) return false;') < space_body.index('std::scoped_lock lock(mutex_);')
# The stored sign-in the main loop reads (SdkHost.hpp StoredSignIn): its
# members, and the reads and publication the methods above call.
header = (root / 'src/SdkHost.hpp').read_text()
stored = header.index('  struct StoredSignIn {')
stored_end = header.index('OrderedWorker storedSignInReader_;', stored) + len('OrderedWorker storedSignInReader_;')
stored_members = header[stored:stored_end]
for signature in ('SdkHost::StoredSignIn SdkHost::ReadStoredSignIn(',
                  'SdkHost::StoredSignInAsk SdkHost::AskStoredSignInLocked(',
                  'void SdkHost::PublishStoredSignIn(',
                  'SdkHost::StoredSignIn SdkHost::ReadStoredSignInNow(',
                  'void SdkHost::ReadStoredSignInOffMain(',
                  'SdkHost::StoredSignIn SdkHost::PublishedStoredSignIn(',
                  'void SdkHost::HoldStoredSignIn(',
                  'void SdkHost::EndStoredSignInHold(',
                  'std::string SdkHost::StoredByJwt('):
    start = source.index(signature)
    methods.append(source[start:source.index('\n}\n', start) + 3])
window = (root / 'src/MainWindow.cpp').read_text()
start = window.index('  host_.SetAuthStateHandler(')
end = window.index('\n  });', start) + len('\n  });')
methods.append('void MainWindow::InstallAuthHandler() {\n' + window[start:end] + '\n}\n')
start = window.index('void MainWindow::TellSidecarSignIn(')
methods.append(window[start:window.index('\n}\n', start) + 3])
actual = '\n'.join(methods)
if args.negative_control == 'epoch':
    actual = actual.replace('!AuthEpochCurrent(authEpoch)', 'false && !AuthEpochCurrent(authEpoch)')
if args.negative_control == 'async-logout':
    actual = actual.replace('localState_->logout();', 'asyncLocalState_->logout([](bool) {});')
if args.negative_control == 'unread-sign-in':
    # the sign-in's stored sign-in is not read before the window is told
    if 'if (published) ReadStoredSignInNow();' not in actual:
        raise SystemExit('FinishNetworkClientRegistration no longer reads as this control expects')
    actual = actual.replace('if (published) ReadStoredSignInNow();', '')
if args.negative_control == 'unnoted-sign-in':
    # the network that signs in is not noted before its client step
    note = 'if (AuthEpochCurrent(authEpoch)) NoteSignIn(byJwt);'
    if actual.count(note) != 2:
        raise SystemExit('the sign-ins are no longer noted as this control expects')
    actual = actual.replace(note, '')
fixture = (root / 'tests/AuthSessionRegression.cpp').read_text().replace('// @ACTUAL_METHODS@', actual)
fixture = fixture.replace('// @STORED_SIGN_IN_MEMBERS@', stored_members)
with tempfile.TemporaryDirectory(prefix='urnetwork-auth-session-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-pthread',
                    '-O0', '-I', str(root / 'src'), str(cpp), '-o', str(exe)], check=True)
    result = subprocess.run([str(exe)], timeout=20)
    if args.negative_control:
        if result.returncode == 0:
            raise SystemExit('negative control unexpectedly passed')
        print('Negative control rejected:', args.negative_control)
    else:
        result.check_returncode()
