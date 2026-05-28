import importlib.util
import pathlib
import tempfile
import unittest


SCRIPT = pathlib.Path(__file__).with_name("patch_d3d_vertex_buffer_null_guard_exe.py")


def load_module():
    spec = importlib.util.spec_from_file_location("patch_d3d_vertex_buffer_null_guard_exe", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class D3DVertexBufferNullGuardPatchTests(unittest.TestCase):
    def test_stub_checks_device_before_vtable_deref_and_reports_failed_create(self):
        module = load_module()
        stub = module.build_stub()

        self.assertEqual(len(stub), module.STUB_LEN)
        self.assertIn(bytes.fromhex("85c0"), stub, "stub must test the loaded device pointer")
        self.assertIn(bytes.fromhex("83c414"), stub, "failure path must clean the five pre-pushed args")
        self.assertIn(bytes.fromhex("b868087688"), stub, "failure path must return a failing D3D HRESULT")

    def test_patch_bytes_is_idempotent_and_reversible_on_a_copy(self):
        module = load_module()
        source = pathlib.Path(r"C:\Arcane\NostaleClientX.exe")
        if not source.is_file():
            self.skipTest(f"client exe not found: {source}")

        original = source.read_bytes()
        with tempfile.TemporaryDirectory() as tmp:
            copy = pathlib.Path(tmp) / "NostaleClientX.exe"
            copy.write_bytes(original)

            module.revert_exe(copy)
            unpatched = copy.read_bytes()

            patched, changed = module.patch_exe(copy, backup=False)
            self.assertTrue(changed)
            self.assertNotEqual(module.sha256_hex(unpatched), patched)

            patched_again, changed_again = module.patch_exe(copy, backup=False)
            self.assertFalse(changed_again)
            self.assertEqual(patched, patched_again)

            reverted, reverted_changed = module.revert_exe(copy)
            self.assertTrue(reverted_changed)
            self.assertEqual(module.sha256_hex(unpatched), reverted)


if __name__ == "__main__":
    unittest.main()
