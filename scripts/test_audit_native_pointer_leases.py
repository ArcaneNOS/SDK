from __future__ import annotations

import importlib.util
import pathlib
import unittest


SCRIPT = pathlib.Path(__file__).with_name("audit_native_pointer_leases.py")
SPEC = importlib.util.spec_from_file_location("audit_native_pointer_leases", SCRIPT)
assert SPEC and SPEC.loader
AUDIT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(AUDIT)


class NativePointerLeaseAuditTests(unittest.TestCase):
    def test_reports_raw_global_object_cache(self):
        violations = AUDIT.find_violations("static uintptr_t g_status_timer_window = 0;\n")
        self.assertTrue(any("g_status_timer_window" in item for item in violations))

    def test_allows_code_address_suffix(self):
        violations = AUDIT.find_violations(
            "static uintptr_t g_title_window_refresh_original = 0;\n"
        )
        self.assertEqual(violations, [])

    def test_reports_raw_object_field_in_persistent_record(self):
        source = """
typedef struct Cache {
    uintptr_t window;
    ArcaneNativeLease button;
} Cache;
"""
        violations = AUDIT.find_violations(source)
        self.assertTrue(any("Cache.window" in item for item in violations))
        self.assertFalse(any("Cache.button" in item for item in violations))


if __name__ == "__main__":
    unittest.main()
