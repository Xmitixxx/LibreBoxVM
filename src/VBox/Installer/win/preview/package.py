#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Assembles the unsigned LibreBoxVM Windows x64 preview from a finished build."""

import argparse
import os
import shutil
import subprocess
from pathlib import Path

import pefile

# The manager has more imports than the default limit, beyond which pefile
# silently drops the remaining DLLs.
pefile.MAX_IMPORT_SYMBOLS = 0x100000

ROOT = Path(__file__).resolve().parents[5]
PLUGINS = ('platforms/qwindows', 'styles/qmodernwindowsstyle', 'imageformats/qsvg', 'imageformats/qico',
           'imageformats/qjpeg', 'iconengines/qsvgicon', 'tls/qschannelbackend',
           'networkinformation/qnetworklistmanager', 'sqldrivers/qsqlite')
REQUIRED = ('LibreBoxVM.exe', 'VirtualBoxVM.exe', 'VBoxManage.exe', 'VBoxHeadless.exe', 'VBoxSVC.exe', 'VBoxC.dll',
            'VBoxProxyStub.dll', 'VBoxVMM.dll', 'VBoxDD.dll', 'VBoxDD2.dll', 'UICommon.dll', 'VBoxEFI-amd64.fd',
            'Libreboot-amd64.rom', 'cpu-models.txt', 'gpu-models.txt')


def copy(src, folder):
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, folder)


def add_dependencies(app, qt):
    """Copies the Qt DLLs the binaries import; returns imports found nowhere."""
    system = Path(os.environ['SystemRoot'], 'System32')
    queue = [*app.rglob('*.dll'), *app.glob('*.exe')]
    missing = set()
    for binary in queue:  # Grows while Qt DLLs are being added.
        with pefile.PE(str(binary), fast_load=True) as image:
            image.parse_data_directories([pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_IMPORT']])
            names = [entry.dll.decode() for entry in getattr(image, 'DIRECTORY_ENTRY_IMPORT', [])]
        for name in names:
            if (app / name).exists() or name.lower().startswith(('api-ms-', 'ext-ms-')):
                continue
            if (qt / 'bin' / name).exists():
                copy(qt / 'bin' / name, app)
                queue.append(app / name)
            elif not (system / name).exists():
                missing.add(f'{binary.name}: {name}')
    return missing


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bin', type=Path, required=True, help='kBuild bin directory')
    parser.add_argument('--qt', type=Path, required=True, help='Qt msvc2022_64 directory')
    parser.add_argument('--redist', type=Path, required=True, help='Visual C++ Redist/MSVC directory')
    parser.add_argument('--commit', required=True, help='source commit, for Preview.txt')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()

    dest = args.output / 'LibreBoxVM-Windows-x64'
    app = dest / 'app'
    app.mkdir(parents=True)

    for pattern in ('*.exe', '*.dll', '*-models.txt', 'VBoxEFI-x86.fd', 'VBoxEFI-amd64.fd', 'Libreboot-amd64.rom'):
        for file in args.bin.glob(pattern):
            copy(file, app)
    (app / 'VirtualBox.exe').rename(app / 'LibreBoxVM.exe')
    absent = [name for name in REQUIRED if not (app / name).exists()]
    if absent:
        raise SystemExit('Missing from the build: ' + ', '.join(absent))
    shutil.copytree(args.bin / 'nls', app / 'nls')
    copy(ROOT / 'src/VBox/Frontends/VBoxManage/VBoxEmulate.py', app)

    for plugin in PLUGINS:
        copy(args.qt / 'plugins' / f'{plugin}.dll', app / Path(plugin).parent)
    for file in (args.qt / 'translations').glob('qtbase_*.qm'):
        copy(file, app / 'translations')
    runtimes = sorted(args.redist.glob('14.*/x64/Microsoft.VC143.CRT'),
                      key=lambda path: tuple(map(int, path.parts[-3].split('.'))))
    if not runtimes:
        raise SystemExit(f'No Visual C++ 14.3 runtime in {args.redist}')
    for file in runtimes[-1].glob('*.dll'):
        copy(file, app)

    missing = add_dependencies(app, args.qt)
    if missing:
        raise SystemExit('Unresolved imports: ' + ', '.join(sorted(missing)))

    for name in ('README.md', 'LICENSE.txt', 'COPYING', 'COPYING.LIB', 'COPYING.CDDL', 'THIRD_PARTY_LICENSES.txt'):
        copy(ROOT / name, dest)
    shutil.copytree(ROOT / 'doc/manual/en_US/dita/licensing/vbox-base', dest / 'licenses')
    # cmd.exe needs CRLF line endings.
    for name in ('Setup.cmd', 'Preview.txt'):
        text = (ROOT / 'src/VBox/Installer/win/preview' / name).read_text('ascii').replace('@COMMIT@', args.commit)
        (dest / name).write_text(text, 'ascii', newline='\r\n')

    subprocess.run([str(app / 'VBoxManage.exe'), '--version'], check=True)
    print(f'{dest}: {sum(1 for f in dest.rglob("*") if f.is_file())} files')


if __name__ == '__main__':
    main()
