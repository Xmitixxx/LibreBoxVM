# $Id$
# Regression tests for VBoxEmulate.
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_tstvboxemulate Test command construction without starting a VM."""

from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import VBoxEmulate as emulator


class LaunchTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.disk = self.root / 'media,with space.vdi'
        self.disk.touch()

    def build(self, *args):
        return emulator.command(emulator.parser().parse_args(args), self.root)

    def test_snapshot(self):
        cmd, export = self.build('--disk', str(self.disk), '--lean', '--serial')
        self.assertIsNone(export)
        self.assertIn('tcg,thread=single', cmd)
        self.assertIn('512', cmd)
        self.assertIn('stdio', cmd)
        self.assertIn('if=virtio,format=vdi,snapshot=on,file=' + str(self.disk).replace(',', ',,'), cmd)

    def test_persistent_opt_in(self):
        cmd, _ = self.build('--disk', str(self.disk), '--persist')
        self.assertIn('snapshot=off', cmd[cmd.index('-drive') + 1])

    def test_arm(self):
        cmd, _ = self.build('--arch', 'aarch64', '--headless', '--kernel', str(self.disk))
        self.assertEqual(cmd[:3], ['qemu-system-aarch64', '-machine', 'virt'])
        self.assertIn('max', cmd)

    def test_arm_display(self):
        cmd, _ = self.build('--arch', 'aarch64', '--kernel', str(self.disk))
        self.assertIn('virtio-gpu-pci', cmd)
        cmd, _ = self.build('--arch', 'arm', '--kernel', str(self.disk), '--headless')
        self.assertNotIn('virtio-gpu-pci', cmd)
        with self.assertRaises(ValueError):
            self.build('--arch', 'aarch64')

    @patch('VBoxEmulate.subprocess.run')
    def test_arm_probe(self, run):
        run.return_value.returncode = 0
        run.return_value.stdout = bytes.fromhex('83d00f41')
        for arch in ('arm', 'aarch64'):
            args = emulator.parser().parse_args(['--arch', arch, '--test-arm'])
            self.assertEqual(emulator.test_arm(args, self.root), 0)
            cmd = run.call_args.args[0]
            self.assertEqual(cmd[0], 'qemu-system-' + arch)
            self.assertNotIn('-drive', cmd)
            self.assertIn('tcg', cmd)
            self.assertEqual(cmd[cmd.index('-nic') + 1], 'none')
            args.disk = str(self.disk)
            with self.assertRaises(ValueError):
                emulator.test_arm(args, self.root)
        self.assertEqual(run.call_count, 2)

    def test_board(self):
        cmd, _ = self.build('--arch', 'ppc64', '--machine', 'pseries')
        self.assertEqual(cmd[:3], ['qemu-system-ppc64', '-machine', 'pseries'])

    def test_reject_invalid(self):
        for args in [('--arch', '../evil'), ('--arch', 'ppc64'), ('--memory', '0'),
                     ('--cpus', '-1'), ('--persist',), ('--append', 'console=ttyS0'),
                     ('--gpu', 'virtio-gl', '--headless'), ('--vfio', '0000:03:00.0'),
                     ('--native', '--vm', 'test', '--disk', str(self.disk))]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                self.build(*args)

    def test_native(self):
        cmd, _ = self.build('--native', '--vm', 'My VM', '--affinity', '0-2')
        self.assertEqual(cmd, ['VBoxHeadless', '--startvm', 'My VM', '--vrde', 'off'])

    @patch('VBoxEmulate.subprocess.check_output')
    def test_medium(self, info):
        uuid = '11111111-2222-3333-4444-555555555555'
        info.return_value = 'VMState="poweroff"\nmemory=768\ncpus=3\n"SATA-ImageUUID-0-0"="' + uuid + '"'
        cmd, export = self.build('--vm', 'Test', '--medium', uuid)
        self.assertIn('768', cmd)
        self.assertIn('3', cmd)
        self.assertEqual(export, ['VBoxManage', 'mediumio', '--disk=' + uuid, 'cat',
                                  '--output=' + str(self.root / 'disk.raw')])
        self.assertFalse((self.root / 'disk.raw').exists())
        with self.assertRaises(ValueError):
            self.build('--vm', 'Test', '--medium', '0' * 36)
        info.return_value = 'VMState="running"'
        with self.assertRaises(ValueError):
            self.build('--vm', 'Test')

    def test_cpuset(self):
        for pmu, cpus in [('cpu_core', '0-3,6'), ('cpu_atom', '4-5')]:
            path = self.root / 'bus/event_source/devices' / pmu
            path.mkdir(parents=True)
            (path / 'cpus').write_text(cpus)
        allowed = {2, 4, 5, 6}
        self.assertEqual(emulator.affinity('performance', allowed, self.root), {2, 6})
        self.assertEqual(emulator.affinity('efficiency', allowed, self.root), {4, 5})
        self.assertEqual(emulator.affinity('1-4', allowed), {2, 4})
        with self.assertRaises(ValueError):
            emulator.affinity('0', allowed)
        with self.assertRaises(ValueError):
            emulator.cpu_set('2-999999999')

    def test_l3(self):
        cache = self.root / 'devices/system/cpu/cpu0/cache/index3'
        cache.mkdir(parents=True)
        (cache / 'level').write_text('3')
        (cache / 'shared_cpu_list').write_text('0-3')
        self.assertEqual(emulator.affinity('shared-l3', {0, 3, 5}, self.root), {0, 3})


if __name__ == '__main__':
    unittest.main()
