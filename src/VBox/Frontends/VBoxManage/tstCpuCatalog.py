# $Id$
# SPDX-License-Identifier: GPL-3.0-only
"""@page pg_tstcpucatalog Check coverage of the shipped CPU name catalogue."""

from pathlib import Path
import unittest


class CatalogTests(unittest.TestCase):
    def test_labels(self):
        """Check that the GUI can save all presets without truncation."""
        root = Path(__file__).resolve().parents[2] / 'Frontends/VirtualBox/profiles'
        for kind, limit, encoding in [('cpu', 48, 'ascii'), ('gpu', 192, 'utf-8')]:
            lines = (root / (kind + '-models.txt')).read_text(encoding='utf-8').splitlines()
            labels = [line if kind == 'cpu' else line[10:] for line in lines if line and not line.startswith('#')]
            self.assertGreater(len(labels), 0)
            for label in labels:
                self.assertTrue(label.isprintable() and label.strip(), label)
                self.assertLessEqual(len(label.encode(encoding)), limit, label)
                self.assertNotEqual(label.lower(), 'default')


if __name__ == '__main__':
    unittest.main()
