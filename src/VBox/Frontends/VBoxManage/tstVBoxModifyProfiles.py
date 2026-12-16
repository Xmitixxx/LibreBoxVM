# $Id$
# End-to-end tests for the Xmitixxx modifyvm options.
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_tstvboxprofiles Check a disposable VM using the built VBoxManage in PATH."""

import os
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
            self.manage(*modify, '--bios-rom', 'default', '--efi-rom', 'default', '--gpu-name', 'default',
                        '--x86-cpu-brand', 'default', '--serial-console', 'off')
            self.assertFalse(ET.parse(config).findall('.//{*}CpuIdLeaf'))
            self.assertNotIn('VBoxInternal2/', config.read_text())
            self.assertIn('uart1="off"', self.manage('showvminfo', 'ProfileTest', '--machinereadable'))
            self.manage('unregistervm', 'ProfileTest')


if __name__ == '__main__':
    unittest.main()
