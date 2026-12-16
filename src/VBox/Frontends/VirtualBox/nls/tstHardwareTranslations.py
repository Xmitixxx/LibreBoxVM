#!/usr/bin/env python3
# $Id$
# SPDX-License-Identifier: GPL-3.0-only
"""Check VM hardware translations against Qt's extraction and optional built catalogs."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def messages(root):
    """Read the hardware context, ignoring retired strings."""
    return {msg.findtext('source'): msg.findtext('translation')
            for msg in root.findall(".//context[name='UIHardwareOptions']/message")
            if msg.find('translation').get('type') not in ('vanished', 'obsolete')}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--lupdate', default='lupdate')
    parser.add_argument('--lconvert', default='lconvert')
    parser.add_argument('--compiled', type=Path, help='Directory containing VirtualBox_*.qm')
    args = parser.parse_args()
    base = Path(__file__).resolve().parent
    settings = base.parent / 'src' / 'settings'
    sources = ['UIHardwareOptions.h', 'UIHardwareOptions.cpp', 'UIAdvancedSettingsDialogSpecific.cpp',
               'machine/UIMachineSettingsSystem.cpp', 'machine/UIMachineSettingsDisplay.cpp']
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp) / 'extracted.ts'
        subprocess.run([args.lupdate, *[settings / name for name in sources],
                        '-locations', 'none', '-ts', target], check=True)
        expected = messages(ET.parse(target))
    if not expected:
        raise SystemExit('No hardware translations extracted')
    count = 0
    for path in sorted(base.glob('VirtualBox_*.ts')):
        if path.stem == 'VirtualBox_en':  # English uses the source text.
            continue
        tree = ET.parse(path)
        entries = messages(tree)
        if expected.keys() != entries.keys():
            raise SystemExit(f'{path.name}: inconsistent sources {expected.keys() ^ entries.keys()}')
        if path.stem == 'VirtualBox_xx_YY':
            continue
        for source, value in entries.items():
            if not value or Counter(re.findall(r'%[0-9]+', source)) != Counter(re.findall(r'%[0-9]+', value)):
                raise SystemExit(f'{path.name}: invalid translation for {source!r}')
        if args.compiled:
            qm = args.compiled / path.with_suffix('.qm').name
            output = subprocess.check_output([args.lconvert, '-of', 'ts', '-i', qm])
            compiled = messages(ET.fromstring(output))
            for source, value in entries.items():
                if compiled.get(source, source) != value:
                    raise SystemExit(f'{qm.name}: missing or outdated translation for {source!r}')
        count += 1
    print(f'Checked {len(expected)} hardware messages in {count} localized catalogs.')


if __name__ == '__main__':
    main()
