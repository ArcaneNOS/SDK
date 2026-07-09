import hashlib
import pathlib
import unittest

import pefile
from capstone import CS_ARCH_X86, CS_MODE_32, Cs


ROOT = pathlib.Path(__file__).resolve().parents[1]
EXE = pathlib.Path(r"C:\Arcane\Arcane.exe")
EXPECTED_SHA256 = "19ba79fb2eca94a58ce4535211ccbcad6b7334df1c2d094360b6b54cc49f4f23"

CONTRACTS = {
    "HitVisualAuxBranch": (
        0x005A093B,
        bytes.fromhex("8B 96 BC 00 00 00 83 7A 04 00 0F 8F 05 04 00 00"),
    ),
    "HitVisualCallbackKind4": (
        0x005A0ADE,
        bytes.fromhex("8B D0 8B C6 B1 01 8B 30 FF 56 48"),
    ),
    "HitVisualCallbackDefault": (
        0x005A0D41,
        bytes.fromhex("8B D0 8B C6 B1 01 8B 30 FF 56 48"),
    ),
    "StaleTargetStatusEntry": (
        0x007331EC,
        bytes.fromhex("53 56 57 8B FA 8B F0 33 DB"),
    ),
    "NativeUiMemberRefreshGuard": (
        0x00580081,
        bytes.fromhex("8D 55 F8 8B 86 E8 00 00 00 0F BF 00"),
    ),
    "WorldPlayerUpdateGuard": (
        0x0057009E,
        bytes.fromhex("A1 A4 DD 91 00 8B 40 20 80 B8 A9 00 00 00 08 0F 85 89 00 00 00"),
    ),
    "MissingGlyphGuard": (
        0x00480222,
        bytes.fromhex("8B F8 A1 58 12 78 00"),
    ),
}


class CrashHookContracts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pe = pefile.PE(str(EXE), fast_load=True)
        cls.base = cls.pe.OPTIONAL_HEADER.ImageBase
        cls.disassembler = Cs(CS_ARCH_X86, CS_MODE_32)

    def test_production_hash_is_the_approved_release(self):
        self.assertEqual(hashlib.sha256(EXE.read_bytes()).hexdigest(), EXPECTED_SHA256)

    def test_exact_contract_bytes_match_production(self):
        for name, (va, expected) in CONTRACTS.items():
            with self.subTest(name=name):
                actual = self.pe.get_data(va - self.base, len(expected))
                self.assertEqual(actual, expected)

    def test_contracts_end_on_instruction_boundaries(self):
        for name, (va, expected) in CONTRACTS.items():
            with self.subTest(name=name):
                decoded = list(self.disassembler.disasm(expected, va))
                self.assertTrue(decoded)
                self.assertEqual(
                    sum(instruction.size for instruction in decoded), len(expected)
                )

    def test_fastmm_faults_are_not_hook_contracts(self):
        self.assertNotIn(0x00409673, {va for va, _ in CONTRACTS.values()})
        self.assertNotIn(0x00409726, {va for va, _ in CONTRACTS.values()})


if __name__ == "__main__":
    unittest.main()
