"""Protect the original gameplay source during the interface-only port.

Baseline: integrated Prisma QAM, commit 9e5d0de.
Update these digests only for an explicitly approved gameplay change.
"""
import hashlib
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FusionBackendParity(unittest.TestCase):
    def test_original_runtime_source(self):
        expected = {'include/RuntimeState.h': '1ee9436ee2de447fcbb610824fcc31de24aa755574b427dbf484919d98a36c6d', 'src/RuntimeState.cpp': 'e88ce108ee6fe905c84ac8befdfe3211fb698e9ad9dfa5ab0b4c29f4eb25a2e6'}
        for path, digest in expected.items():
            with self.subTest(path=path):
                self.assertEqual(hashlib.sha256((ROOT / path).read_bytes()).hexdigest(), digest)

    def test_original_weapon_refresh(self):
        data = (ROOT / 'src/EquippedWeaponRefresh.cpp').read_bytes()
        start = data.index(b'    bool RefreshModifiedEquippedItem(')
        end = data.index(b'\n    }', start) + len(b'\n    }')
        self.assertEqual(hashlib.sha256(data[start:end]).hexdigest(),
                         "937864571f58a8097a34e230fa3eed728290f9116077a7f8a3d939341db3c49b")

    def test_original_dispatch(self):
        bridge = (ROOT / 'fusion/FusionQamBridge.cpp').read_text()
        self.assertIn('ExecuteAttachmentTransaction(request', bridge)
        self.assertIn('RefreshModifiedEquippedItem(player, weapon)', bridge)
