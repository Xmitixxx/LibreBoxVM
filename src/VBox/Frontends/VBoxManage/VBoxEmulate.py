#!/usr/bin/env python3
# $Id$
# VBoxEmulate - Run a temporary machine with an external QEMU system emulator.
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_vboxemulate VBoxEmulate
Read selected settings from VBoxManage and build a shell-free QEMU command.
"""

import argparse
import json
import os
import platform
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile


def cpu_set(spec):
    """Expand Linux CPU lists such as 0-3,6."""
    result = set()
    for item in spec.strip().split(','):
        first, _, last = item.partition('-')
        if not re.fullmatch(r'[0-9]{1,6}(?:-[0-9]{1,6})?', item) or int(last or first) < int(first):
            raise ValueError('Invalid host CPU list')
        result.update(range(int(first), int(last or first) + 1))
    return result


def affinity(policy, allowed, root=Path('/sys')):
    """Restrict the emulator to a core class or a shared L3 within the caller's cpuset."""
    if policy in ('performance', 'efficiency'):
        pmu = 'cpu_core' if policy == 'performance' else 'cpu_atom'
        selected = allowed & cpu_set((root / 'bus/event_source/devices' / pmu / 'cpus').read_text())
    elif policy == 'shared-l3':
        groups = []
        for cpu in sorted(allowed):
            for cache in (root / f'devices/system/cpu/cpu{cpu}/cache').glob('index*'):
                if (cache / 'level').read_text().strip() == '3':
                    groups.append(allowed & cpu_set((cache / 'shared_cpu_list').read_text()))
        selected = max(groups, key=len, default=set())
    else:
        selected = allowed & cpu_set(policy)
    if not selected:
        raise ValueError('No eligible host CPUs for this policy')
    return selected


def regular(path):
    """Resolve local image files and reject host devices."""
    path = Path(path).resolve(strict=True)
    if not path.is_file():
        raise ValueError(f'Expected a regular file, got {path}')
    return str(path)


def vm_settings(name):
    """Read only the required fields. Never evaluate shell assignments."""
    if name.startswith('-'):
        raise ValueError('Use the VM UUID for names beginning with a dash')
    info = subprocess.check_output(['VBoxManage', 'showvminfo', name, '--machinereadable'],
                                   text=True, encoding='utf-8')
    data = {}
    disks = set()
    for line in info.splitlines():
        key, _, value = line.partition('=')
        if key in ('VMState', 'memory', 'cpus'):
            data[key] = value.strip('"')
        if re.fullmatch(r'".+-ImageUUID-[0-9]+-[0-9]+"', key):
            disks.add(value.strip('"').lower())
    if data.get('VMState') != 'poweroff':
        raise ValueError('The VirtualBox VM must be powered off')
    return int(data['memory']), int(data['cpus']), disks


def vfio_device(address):
    """Require an already isolated, pre-bound Linux PCI function."""
    if sys.platform != 'linux' or not re.fullmatch(r'[0-9a-f]{4}:[0-9a-f]{2}:[01][0-9a-f]\.[0-7]', address):
        raise ValueError('VFIO requires Linux and a PCI address like 0000:01:00.0')
    dev = Path('/sys/bus/pci/devices') / address
    if (dev / 'driver').resolve(strict=True).name != 'vfio-pci':
        raise ValueError(f'{address} is not bound to vfio-pci')
    if len(list((dev / 'iommu_group').resolve(strict=True).joinpath('devices').iterdir())) != 1:
        raise ValueError('Only single-device IOMMU groups are accepted')
    return 'vfio-pci,host=' + address


def parser():
    """Define the independent emulation front end."""
    p = argparse.ArgumentParser(description='Launch QEMU with temporary writes by default. Native VBoxHeadless uses the real VM disks.')
    p.add_argument('--test-arm', action='store_true', help='probe an ARM CPU on QEMU virt in isolation without VM disks')
    p.add_argument('--native', action='store_true', help='start --vm in VBoxHeadless with optional host affinity')
    p.add_argument('--vm', help='powered-off VirtualBox VM to read RAM and CPU count from')
    p.add_argument('--arch', default='x86_64', help='installed qemu-system target, e.g. aarch64')
    p.add_argument('--machine', help='board model, required for non-PC/non-virt targets')
    p.add_argument('--accel', choices=['tcg', 'kvm', 'hvf', 'whpx'], default='tcg')
    p.add_argument('--cpu', help='QEMU CPU model')
    p.add_argument('--cpus', type=int)
    p.add_argument('--memory', type=int, help='RAM in MiB')
    p.add_argument('--lean', action='store_true', help='default to 1 vCPU and 512 MiB, use single-thread TCG')
    p.add_argument('--affinity', help='Linux only: performance, efficiency, shared-l3 or CPU list')
    p.add_argument('--firmware', help='BIOS or EFI image compatible with this QEMU board')
    p.add_argument('--kernel')
    p.add_argument('--append', help='kernel command line')
    media = p.add_mutually_exclusive_group()
    media.add_argument('--disk', help='local standalone image')
    media.add_argument('--medium', help='attached VirtualBox disk UUID to copy into temporary raw storage')
    p.add_argument('--format', choices=['raw', 'vdi', 'vmdk', 'qcow2', 'vpc', 'vhdx', 'qed'])
    p.add_argument('--persist', action='store_true', help='allow writes to the specified standalone --disk')
    p.add_argument('--iso')
    p.add_argument('--virtio-net', action='store_true', help='enable user-mode networking')
    p.add_argument('--gpu', choices=['default', 'none', 'virtio', 'virtio-gl'], default='default')
    p.add_argument('--serial', action='store_true', help='connect the serial console to standard I/O')
    p.add_argument('--headless', action='store_true')
    p.add_argument('--vfio', help='Linux only: pre-bound isolated PCI function, requires KVM')
    p.add_argument('--dry-run', action='store_true', help='print JSON without exporting disks or launching QEMU')
    return p


def command(args, temporary):
    """Construct an argv vector and an optional read-only VirtualBox export."""
    if args.native:
        if not args.vm or args.vm.startswith('-'):
            raise ValueError('Native launch requires --vm NAME or UUID')
        defaults = vars(parser().parse_args([]))
        if any(value != defaults[key] for key, value in vars(args).items()
               if key not in ('native', 'vm', 'affinity', 'dry_run')):
            raise ValueError('Native launch accepts only --vm, --affinity and --dry-run')
        return ['VBoxHeadless', '--startvm', args.vm, '--vrde', 'off'], None
    if not re.fullmatch('[a-z0-9_][a-z0-9_-]*', args.arch):
        raise ValueError('Invalid architecture')
    board = {'x86_64': 'q35', 'i386': 'pc', 'arm': 'virt', 'aarch64': 'virt',
             'riscv32': 'virt', 'riscv64': 'virt'}.get(args.arch)
    board = args.machine or board
    if not board or not re.fullmatch('[A-Za-z0-9_.-]+', board):
        raise ValueError('Specify a valid --machine board model')
    if args.cpu and not re.fullmatch('[A-Za-z0-9_.-]+', args.cpu):
        raise ValueError('Expected a CPU model name')
    memory, cpus, attached = vm_settings(args.vm) if args.vm else (1024, 2, set())
    if args.lean:
        memory, cpus = 512, 1
    memory = memory if args.memory is None else args.memory
    cpus = cpus if args.cpus is None else args.cpus
    if not (1 <= memory <= 16777216 and 1 <= cpus <= 4096):
        raise ValueError('Invalid memory size or CPU count')
    accel = 'tcg,thread=single' if args.lean and args.accel == 'tcg' else args.accel
    cmd = ['qemu-system-' + args.arch, '-machine', board, '-accel', accel,
           '-m', str(memory), '-smp', str(cpus), '-nic', 'user,model=virtio-net-pci' if args.virtio_net else 'none']
    cpu = args.cpu
    gpu = args.gpu
    if args.arch in ('aarch64', 'arm') and board == 'virt':
        if args.accel != 'tcg' and platform.machine().lower() in ('x86_64', 'i386', 'i686', 'amd64'):
            raise ValueError('Use TCG for ARM emulation on an x86 host')
        if not args.kernel and not args.firmware and not args.dry_run:
            raise ValueError('ARM virt requires a matching kernel or firmware. Use --test-arm for a diskless CPU test.')
        if not args.headless and gpu == 'default':
            gpu = 'virtio'
    if not cpu and args.accel in ('hvf', 'kvm'):
        cpu = 'host'
    if not cpu and args.arch == 'aarch64' and board == 'virt':
        cpu = 'max'
    if cpu:
        cmd.extend(['-cpu', cpu])
    if args.firmware:
        cmd.extend(['-bios', regular(args.firmware)])
    if args.kernel:
        cmd.extend(['-kernel', regular(args.kernel)])
    if args.append:
        if not args.kernel:
            raise ValueError('--append requires --kernel')
        cmd.extend(['-append', args.append])
    if (args.persist or args.format) and not args.disk:
        raise ValueError('--persist and --format require a standalone --disk')
    export = None
    if args.medium:
        if (not re.fullmatch('[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}', args.medium)
                or args.medium.lower() not in attached):
            raise ValueError('Use an attached disk UUID from --vm')
        path = str(temporary / 'disk.raw')
        export = ['VBoxManage', 'mediumio', '--disk=' + args.medium, 'cat', '--output=' + path]
        fmt = 'raw'
    elif args.disk:
        path = regular(args.disk)
        suffix = Path(path).suffix.lower()[1:]
        fmt = args.format or {'vhd': 'vpc', 'img': 'raw', 'raw': 'raw', 'qcow2': 'qcow2',
                              'vdi': 'vdi', 'vmdk': 'vmdk', 'vhdx': 'vhdx', 'qed': 'qed'}.get(suffix)
        if not fmt:
            raise ValueError('Specify the disk format with --format')
    if args.medium or args.disk:
        snapshot = 'off' if args.persist or args.medium else 'on'
        cmd.extend(['-drive', f'if=virtio,format={fmt},snapshot={snapshot},file=' + path.replace(',', ',,')])
    if args.iso:
        cmd.extend(['-device', 'virtio-scsi-pci,id=scsi0', '-drive',
                    'if=none,id=cd0,media=cdrom,format=raw,readonly=on,file=' + regular(args.iso).replace(',', ',,'),
                    '-device', 'scsi-cd,bus=scsi0.0,drive=cd0'])
    if gpu != 'default':
        cmd.extend(['-vga', 'none'])
        if gpu != 'none':
            cmd.extend(['-device', 'virtio-gpu-gl-pci' if gpu == 'virtio-gl' else 'virtio-gpu-pci'])
    if gpu == 'virtio-gl':
        if args.headless:
            raise ValueError('virtio-gl requires a graphical display')
        cmd.extend(['-display', 'gtk,gl=on'])
    if args.headless:
        cmd.extend(['-display', 'none'])
    if args.serial:
        cmd.extend(['-monitor', 'none', '-serial', 'stdio'])
    if args.vfio:
        if args.accel != 'kvm':
            raise ValueError('VFIO requires --accel kvm')
        cmd.extend(['-device', vfio_device(args.vfio.lower())])
    return cmd, export


# Encoded from tstArmProbe.S. A single CPU writes MIDR to PL011 and powers
# off via PSCI. No disk, firmware image, network or host device is needed.
ARM_PROBES = {
    'arm': bytes.fromhex('102f10ee0914a0e30020c1e52224a0e10020c1e52224a0e10020c1e5'
                          '2224a0e10020c1e52224a0e10800a0e3000448e3700040e1feffffea'),
    'aarch64': bytes.fromhex('020038d50120a1d222000039427c085322000039427c085322000039'
                              '427c085322000039427c0853000180d20080b0f2020000d400000014'),
}


def test_arm(args, temporary):
    """Run a bounded, diskless test independent of the selected VirtualBox VM."""
    if args.arch not in ARM_PROBES:
        raise ValueError('--test-arm requires --arch arm or aarch64')
    defaults = vars(parser().parse_args([]))
    if any(value != defaults[key] for key, value in vars(args).items()
           if key not in ('arch', 'cpu', 'test_arm')):
        raise ValueError('--test-arm accepts only --arch and --cpu')
    cpu = args.cpu or ('cortex-a15' if args.arch == 'arm' else 'max')
    if not re.fullmatch('[A-Za-z0-9_.-]+', cpu):
        raise ValueError('Invalid CPU model')
    probe = temporary / 'midr.bin'
    probe.write_bytes(ARM_PROBES[args.arch])
    cmd = ['qemu-system-' + args.arch, '-machine', 'virt', '-accel', 'tcg', '-cpu', cpu,
           '-m', '256', '-nic', 'none', '-display', 'none', '-monitor', 'none',
           '-serial', 'stdio', '-kernel', str(probe)]
    try:
        result = subprocess.run(cmd, capture_output=True, timeout=8)
    except subprocess.TimeoutExpired as exc:
        raise ValueError(f'{cpu}: ARM probe timed out. Check the CPU architecture.') from exc
    if result.returncode or len(result.stdout) != 4:
        raise ValueError(result.stderr.decode(errors='replace').strip() or 'ARM probe failed')
    midr = int.from_bytes(result.stdout, 'little')
    print(f'ARM OK  |  {args.arch}  |  {cpu}  |  MIDR = 0x{midr:08x}')
    return 0


def main():
    """Launch the emulator and clean up temporary disk copies on exit."""
    p = parser()
    args = p.parse_args()
    try:
        with tempfile.TemporaryDirectory(prefix='VBoxEmulate-') as td:
            if args.test_arm:
                return test_arm(args, Path(td))
            cmd, export = command(args, Path(td))
            selected = None
            if args.affinity:
                if sys.platform != 'linux':
                    raise ValueError('Host CPU affinity requires Linux')
                selected = affinity(args.affinity, os.sched_getaffinity(0))
            if args.dry_run:
                print(json.dumps(dict(command=cmd, export=export, affinity=sorted(selected) if selected else None)))
                return 0
            if not shutil.which(cmd[0]):
                raise ValueError(f'Install {cmd[0]} and add it to PATH')
            if export:
                subprocess.run(export, check=True)
            if selected:
                os.sched_setaffinity(0, selected)
            if args.native and os.name == 'posix':
                # Native launches have no export to clean up. Forward termination signals directly.
                os.rmdir(td)
                os.execvp(cmd[0], cmd)
            return subprocess.call(cmd)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        p.error(str(exc))


def stop_session(_signum, _frame):
    """Unwind subprocess.run/call so the child exits before temporary storage is removed."""
    raise SystemExit(143)


if __name__ == '__main__':
    if os.name == 'posix':
        signal.signal(signal.SIGTERM, stop_session)
    sys.exit(main())
