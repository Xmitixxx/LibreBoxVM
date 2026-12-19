# $Id$
# End-to-end tests for the Xmitixxx modifyvm options.
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_tstvboxprofiles Check a disposable VM using the built VBoxManage in PATH."""

import os
import re
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


class ModifyTests(unittest.TestCase):
    def manage(self, *args, valid=True):
        result = subprocess.run(['VBoxManage', *args], env=self.env, text=True, capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, valid, result.stderr)
        return result.stdout

    @unittest.skipUnless(os.environ.get('VBOX_TEST_PROFILE_BOOT') == '1', 'requires a working x86 VM backend')
    def test_windows_profile_boot(self):
        """Check effective settings in the startup log without installing an OS."""
        with tempfile.TemporaryDirectory(prefix='vbox-profile-boot-') as name:
            root = Path(name)
            self.env = dict(os.environ, VBOX_USER_HOME=name, VBOX_IPC_SOCKETID=root.name)
            vm = 'ProfileBoot'
            self.manage('createvm', '--name', vm, '--basefolder', name, '--register')
            for os_id, controller, cpu, gpu, mode, fallback in [
                    ('Windows10_64', 'vmsvga', True, True, 'dynamic', True),
                    ('Windows11_64', 'vboxsvga', True, True, 'auto', False),
                    ('Windows2022_64', 'vmsvga', False, True, 'auto', True),
                    ('Windows10', 'vmsvga', True, False, 'auto', True),
                    ('Windows10_64', 'vmsvga', False, False, 'auto', False),
                    ('Debian13_64', 'vmsvga', True, True, 'dynamic', False)]:
                with self.subTest(os_id=os_id, cpu=cpu, gpu=gpu):
                    brand = 'IBM Espresso (Nintendo Wii U)'
                    self.manage('modifyvm', vm, '--ostype', os_id, '--memory', '512', '--nic1', 'none',
                                '--paravirt-provider', 'default', '--graphicscontroller', controller, '--vram', '128', '--accelerate-3d', 'on',
                                '--x86-vendor-mode', mode, '--x86-cpu-brand', brand if cpu else 'default',
                                '--gpu-name', 'Matrox G200' if gpu else 'default')
                    self.manage('startvm', vm, '--type', 'headless')
                    try:
                        log = (root / vm / 'Logs' / 'VBox.log').read_text(errors='replace')
                        if cpu:
                            self.assertIn(brand, log)
                            vendor = 'original' if os_id.startswith('Windows') else mode
                            self.assertRegex(log, r'BrandVendorMode\s+<string>\s+= "' + vendor + '"')
                            if mode == 'dynamic' and not os_id.startswith('Windows'):
                                self.assertRegex(log, r'\bName:\s+IBM\s')
                        self.assertEqual('DmiGpuName' in log, gpu)
                        if 'NEM: KVM_CAP' in ' '.join(log.split()) and os_id.startswith('Windows'):
                            self.assertIn("GIM: Using provider 'None'", log)
                            self.assertIn("HyperV is unavailable on KVM", log)
                        self.assertEqual('Windows hardware profile:' in log, fallback)
                        self.assertRegex(log, r'3DEnabled\s+<integer>\s+= 0x0+' + ('0 ' if fallback else '1 '))
                    finally:
                        self.manage('controlvm', vm, 'poweroff')
                    self.assertIn('accelerate3d="on"', self.manage('showvminfo', vm, '--machinereadable'))
                    if mode == 'dynamic':
                        self.assertIn('BrandVendorMode" value="dynamic"', (root / vm / (vm + '.vbox')).read_text())
            # Compare both directions against the vendor exposed without a label.
            native = None
            for label in ('default', 'Intel Core i5-12600', 'AMD Ryzen 5 7600X'):
                self.manage('modifyvm', vm, '--ostype', 'Windows10_64', '--x86-vendor-mode', 'dynamic',
                            '--x86-cpu-brand', label)
                self.manage('startvm', vm, '--type', 'headless')
                try:
                    log = (root / vm / 'Logs' / 'VBox.log').read_text(errors='replace')
                    match = re.search(r'\bName:\s+(GenuineIntel|AuthenticAMD)\b', log)
                    if label == 'default':
                        if not match:
                            break
                        native = match.group(1)
                    else:
                        self.assertIn(label, log)
                        self.assertIsNotNone(match)
                        self.assertEqual(match.group(1), native)
                finally:
                    self.manage('controlvm', vm, 'poweroff')
            self.manage('unregistervm', vm)

    @unittest.skipUnless(os.environ.get('VBOX_TEST_PROFILE_BOOT') == '1', 'requires a working x86 VM backend')
    def test_libreboot_windows_3d_fallback(self):
        """A firmware-induced switch to VMSVGA also needs the Windows 3D safeguard."""
        with tempfile.TemporaryDirectory(prefix='vbox-libreboot-boot-') as name:
            root = Path(name)
            self.env = dict(os.environ, VBOX_USER_HOME=name, VBOX_IPC_SOCKETID=root.name)
            vm = 'LibrebootBoot'
            self.manage('createvm', '--name', vm, '--ostype', 'Windows10_64', '--basefolder', name, '--register')
            self.manage('modifyvm', vm, '--memory', '512', '--nic1', 'none', '--firmware', 'bios',
                        '--bios-rom', 'libreboot', '--chipset', 'piix3', '--ioapic', 'on',
                        '--graphicscontroller', 'vboxsvga', '--accelerate-3d', 'on')
            self.manage('startvm', vm, '--type', 'headless')
            try:
                log = (root / vm / 'Logs' / 'VBox.log').read_text(errors='replace')
                self.assertIn('Libreboot Windows compatibility', log)
                self.assertRegex(log, r'CorebootMode\s+<integer>\s+= 0x0*1\b')
                self.assertRegex(log, r'3DEnabled\s+<integer>\s+= 0x0+\s')
                info = self.manage('showvminfo', vm, '--machinereadable')
                self.assertIn('accelerate3d="on"', info)
                self.assertIn('graphicscontroller="vboxsvga"', info)
            finally:
                self.manage('controlvm', vm, 'poweroff')
            self.manage('unregistervm', vm)

    def test_roundtrip(self):
        with tempfile.TemporaryDirectory(prefix='vbox-profiles-') as name:
            root = Path(name)
            self.env = dict(os.environ, VBOX_USER_HOME=name, VBOX_IPC_SOCKETID=root.name)
            self.manage('createvm', '--name', 'ProfileTest', '--ostype', 'Other_64',
                        '--basefolder', name, '--register')
            modify = ['modifyvm', 'ProfileTest']
            config = root / 'ProfileTest' / 'ProfileTest.vbox'
            rom = root / 'sample ROM.fd'
            rom.write_bytes(b'configuration test only')
            brand = 'IBM Espresso (Nintendo Wii U)'
            self.manage(*modify, '--lean', '--memory', '640', '--bios-rom', str(rom), '--efi-rom', str(rom),
                        '--gpu-name', 'GeForce RTX 5090', '--x86-vendor-mode', 'dynamic', '--x86-cpu-brand', brand, '--serial-console', str(root / 'com1'))
            info = self.manage('showvminfo', 'ProfileTest', '--machinereadable')
            for setting in ['memory=640', 'cpus=1', 'vram=16', 'uart1="0x03f8,4"', 'uartmode1="server,']:
                self.assertIn(setting, info)
            tree = ET.parse(config)
            extra = {e.attrib['name']: e.attrib['value'] for e in tree.findall('.//{*}ExtraDataItem')}
            self.assertEqual(extra['VBoxInternal2/GpuName'], 'GeForce RTX 5090')
            self.assertNotIn('VBoxInternal2/GpuPciId', extra)
            self.assertEqual(extra['VBoxInternal/CPUM/BrandVendorMode'], 'dynamic')
            self.manage(*modify, '--x86-vendor-mode', 'invalid', valid=False)
            self.manage(*modify, '--x86-vendor-mode', 'original')
            self.assertIn('BrandVendorMode" value="original"', config.read_text())
            self.manage(*modify, '--x86-vendor-mode', 'auto')
            self.assertNotIn('BrandVendorMode', config.read_text())
            for key in ('EfiRom', 'BiosRom'):
                self.assertEqual(extra['VBoxInternal2/' + key], str(rom))
            leaves = tree.findall('.//{*}CpuIdLeaf')
            self.assertEqual([int(e.attrib['id']) for e in leaves], list(range(0x80000002, 0x80000005)))
            raw = b''.join(struct.pack('<I', int(e.attrib[reg])) for e in leaves for reg in ('eax', 'ebx', 'ecx', 'edx'))
            self.assertEqual(raw.rstrip(b'\0'), brand.encode())
            for option, value in [('--gpu-name', 'X' * 193), ('--gpu-name', 'two\nlines'),
                                  ('--x86-cpu-brand', 'X' * 49), ('--serial-console', 'relative'),
                                  ('--bios-rom', str(root / 'missing'))]:
                self.manage(*modify, option, value, valid=False)
            self.manage(*modify, '--bios-rom', 'libreboot')
            self.assertIn('VBoxInternal2/BiosRom" value="Libreboot"', config.read_text())
            self.manage(*modify, '--bios-rom', 'default', '--efi-rom', 'default', '--gpu-name', 'default',
                        '--x86-cpu-brand', 'default', '--serial-console', 'off')
            self.assertFalse(ET.parse(config).findall('.//{*}CpuIdLeaf'))
            self.assertNotIn('VBoxInternal2/', config.read_text())
            self.assertIn('uart1="off"', self.manage('showvminfo', 'ProfileTest', '--machinereadable'))
            self.manage('unregistervm', 'ProfileTest')


if __name__ == '__main__':
    unittest.main()
