# $Id$
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_tstcpucatalog Check coverage of the shipped CPU name catalogue."""

from pathlib import Path
import re
import unittest


class CatalogTests(unittest.TestCase):
    def test_vendor_coverage(self):
        """Every catalogue name must match within the first CPUID brand leaf."""
        root = Path(__file__).resolve().parents[2]
        names = (root / 'Frontends/VirtualBox/profiles/cpu-models.txt').read_text(encoding='utf-8')
        source = (root / 'VMM/VMMR3/target-x86/CPUMR3CpuId-x86.cpp').read_text(encoding='utf-8')
        table = source.split('s_aVendors[] =', 1)[1].split('};', 1)[0]
        vendors = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)"\s*\}', table)
        self.assertIn(('IBM', 'IBM         '), vendors)
        for prefix, vendor in vendors:
            self.assertEqual(len(vendor.encode('ascii')), 12, prefix)
        models = [line for line in names.splitlines() if line and not line.startswith('#')]
        self.assertGreater(len(models), 0)
        for model in models:
            brand = model[:16].removeprefix('Mobile ')
            matches = [vendor for prefix, vendor in vendors
                       if brand == prefix or brand.startswith((prefix + ' ', prefix + '('))]
            self.assertEqual(len(matches), 1, model)


if __name__ == '__main__':
    unittest.main()
