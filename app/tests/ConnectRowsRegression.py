#!/usr/bin/env python3
"""Run the Connect page's real contract and session rows against fake widgets.

The contracts list and the session figures are drawn again at every push of
their feeds, once a second and more while traffic moves. Both were cleared and
built anew each time, so a client id the user was selecting in Advanced (the
rows are selectable text so it can be copied) lost its selection at the next
push. ConnectRowsRegression.cpp drives the methods ConnectPage.cpp defines
through a minute of pushes and counts the rows built: a row lives as long as
its peer is listed, its selection with it, while its figures move.
"""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/ConnectPage.cpp').read_text()


def definition(signature, required=True):
    if signature not in source:
        if required:
            raise SystemExit('ConnectPage.cpp no longer defines ' + signature)
        return ''
    start = source.index(signature)
    return source[start:source.index('\n}\n', start) + 3]


methods = [
    definition('ConnectPage::ContractRowView ConnectPage::BuildContractRow(', required=False),
    definition('void ConnectPage::UpdateContractRow(', required=False),
    definition('void ConnectPage::ApplyContractsList('),
    definition('void ConnectPage::ApplySessionRows('),
]
fixture = (root / 'tests/ConnectRowsRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_METHODS@', '\n'.join(methods))
with tempfile.TemporaryDirectory(prefix='urnetwork-connect-rows-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-O0', '-Wall',
                    '-Wextra', '-Werror', '-I', str(root / 'src'), str(cpp), '-o', str(exe)],
                   check=True)
    subprocess.run([str(exe)], timeout=60, check=True)
