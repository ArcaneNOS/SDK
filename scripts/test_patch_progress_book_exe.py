import importlib.util
import pathlib
import sys
import tempfile
import unittest


SCRIPT = pathlib.Path(__file__).with_name("patch_progress_book_exe.py")


def load_module():
    spec = importlib.util.spec_from_file_location("patch_progress_book_exe", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


class ProgressBookPatchTests(unittest.TestCase):
    def test_addresses_are_the_constructor_range_and_startup_gate(self):
        module = load_module()

        self.assertEqual(module.PROGRESS_BOOK_BOUND_VA, 0x005D1C36)
        self.assertEqual(module.LANGUAGE_MODE_GATE_VA, 0x004EB718)
        self.assertEqual(module.PROGRESS_BOOK_ORIG, bytes.fromhex("81fe54240000"))
        self.assertEqual(module.PROGRESS_BOOK_PATCHED, bytes.fromhex("81fe24240000"))
        self.assertEqual(module.LANGUAGE_MODE_GATE_ORIG, bytes.fromhex("745b"))
        self.assertEqual(module.LANGUAGE_MODE_GATE_PATCHED, bytes.fromhex("eb5b"))

    def test_patch_is_idempotent_and_reversible_on_a_copy(self):
        module = load_module()
        source = pathlib.Path(r"C:\Arcane\Arcane.exe")
        if not source.is_file():
            self.skipTest(f"client exe not found: {source}")

        original = source.read_bytes()
        with tempfile.TemporaryDirectory() as tmp:
            copy = pathlib.Path(tmp) / "Arcane.exe"
            copy.write_bytes(original)

            module.revert_exe(copy)
            unpatched = copy.read_bytes()
            unpatched_hash = module.sha256_hex(unpatched)

            patched_hash, changed = module.patch_exe(copy, backup=False)
            patched = copy.read_bytes()
            self.assertTrue(changed)
            self.assertNotEqual(unpatched_hash, patched_hash)
            self.assertEqual(len(unpatched), len(patched))

            progress_off = module.va_to_file_off(patched, module.PROGRESS_BOOK_BOUND_VA)
            language_gate_off = module.va_to_file_off(patched, module.LANGUAGE_MODE_GATE_VA)
            self.assertEqual(
                patched[progress_off:progress_off + len(module.PROGRESS_BOOK_PATCHED)],
                module.PROGRESS_BOOK_PATCHED,
            )
            self.assertEqual(
                patched[language_gate_off:language_gate_off + len(module.LANGUAGE_MODE_GATE_PATCHED)],
                module.LANGUAGE_MODE_GATE_PATCHED,
            )

            patched_again_hash, patched_again_changed = module.patch_exe(copy, backup=False)
            self.assertFalse(patched_again_changed)
            self.assertEqual(patched_hash, patched_again_hash)

            reverted_hash, reverted_changed = module.revert_exe(copy)
            self.assertTrue(reverted_changed)
            self.assertEqual(unpatched_hash, reverted_hash)


if __name__ == "__main__":
    unittest.main()
