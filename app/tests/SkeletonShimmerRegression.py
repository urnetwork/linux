#!/usr/bin/env python3
"""Run the loading bars' real switch (PaneKit.cpp SetSkeleton) over fake widgets.

A bar stands in for a value that isn't there yet, and shimmers. Its style
animation went on for as long as the bar waited, on screen or not: the bars of a
page that is never opened wait for as long as the app runs, and GTK draws the
window's frames for them the whole time. SkeletonShimmerRegression.cpp shows and
hides a page of bars: they move only while they are on screen.
"""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/PaneKit.cpp').read_text()


def definition(signature, end='\n}\n', required=True):
    if signature not in source:
        if required:
            raise SystemExit('PaneKit.cpp no longer defines ' + signature)
        return ''
    start = source.index(signature)
    return source[start:source.index(end, start) + len(end)]


methods = [
    definition('void UpdateShimmer(', required=False),
    definition('constexpr const char* kFollowsMappingKey', end=';\n', required=False),
    definition('void FollowMapping(', required=False),
    definition('void SetSkeleton('),
]
fixture = (root / 'tests/SkeletonShimmerRegression.cpp').read_text()
fixture = fixture.replace('// @ACTUAL_METHODS@', '\n'.join(methods))
with tempfile.TemporaryDirectory(prefix='urnetwork-skeleton-shimmer-') as temp:
    cpp = Path(temp) / 'regression.cpp'
    exe = Path(temp) / 'regression'
    cpp.write_text(fixture)
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++17', '-O0', '-Wall',
                    '-Wextra', '-Werror', '-I', str(root / 'src'), str(cpp), '-o', str(exe)],
                   check=True)
    subprocess.run([str(exe)], timeout=60, check=True)
