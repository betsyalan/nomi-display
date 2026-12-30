import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_boundaries
from support import run_main, write


class CheckBoundariesTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)

    def test_valid_app_includes_and_cmake_pass(self):
        write(self.root, "components/apps/other/CMakeLists.txt",
              "idf_component_register(REQUIRES app_sdk)\n")
        write(self.root, "components/apps/today/include/today_private.h", "")
        write(self.root, "components/apps/today/src/main.c", "\n".join([
            '#include "today_private.h"',
            '#include "app_sdk.h"',
            '#include "core_time/time.h"',
        ]))
        write(self.root, "components/apps/today/CMakeLists.txt",
              'idf_component_register(SRCS "src/main.c" REQUIRES app_sdk)\n')
        self.assertEqual(check_boundaries.find_violations(self.root), [])

    def test_app_forbids_other_app_shell_and_control_includes(self):
        write(self.root, "components/apps/other/include/other.h", "")
        write(self.root, "components/app_shell/shell.h", "")
        write(self.root, "components/core_control/private.h", "")
        write(self.root, "components/apps/today/src/main.c", "\n".join([
            '#include "app_sdk.h"',
            '#include "apps/other/include/other.h"',
            '#include "../../other/include/other.h"',
            '#include "app_shell/shell.h"',
            '#include "core_control/private.h"',
        ]))
        self.assertEqual(check_boundaries.find_violations(self.root), [
            "components/apps/today/src/main.c:2: APP forbidden include: apps/other/include/other.h",
            "components/apps/today/src/main.c:3: APP forbidden include: ../../other/include/other.h",
            "components/apps/today/src/main.c:4: APP forbidden include: app_shell/shell.h",
            "components/apps/today/src/main.c:5: APP forbidden include: core_control/private.h",
        ])

    def test_app_cmake_cannot_require_another_app(self):
        write(self.root, "components/apps/other/CMakeLists.txt",
              "idf_component_register(REQUIRES app_sdk)\n")
        write(self.root, "components/apps/today/CMakeLists.txt", "\n".join([
            "idf_component_register(",
            '  SRCS "src/main.c"',
            "  REQUIRES app_sdk",
            "  PRIV_REQUIRES other app_other",
            ")",
        ]))
        self.assertEqual(check_boundaries.find_violations(self.root), [
            "components/apps/today/CMakeLists.txt:4: APP depends on another APP component: app_other",
            "components/apps/today/CMakeLists.txt:4: APP depends on another APP component: other",
        ])

    def test_core_and_shell_includes(self):
        write(self.root, "components/core_time/src/time.c", "\n".join([
            '#include "core_common.h"',
            '#include "app_sdk.h"',
            '#include "app_shell/shell.h"',
            '#include "apps/today/include/today_app.h"',
        ]))
        write(self.root, "main/app_shell/shell.c", "\n".join([
            '#include "app_sdk.h"',
            '#include "app_registry.h"',
            '#include "core_time/time.h"',
            '#include "apps/today/include/today_app.h"',
        ]))
        self.assertEqual(check_boundaries.find_violations(self.root), [
            "components/core_time/src/time.c:2: Core forbidden include: app_sdk.h",
            "components/core_time/src/time.c:3: Core forbidden include: app_shell/shell.h",
            "components/core_time/src/time.c:4: Core forbidden include: apps/today/include/today_app.h",
            "main/app_shell/shell.c:4: app_shell forbidden include: apps/today/include/today_app.h",
        ])

    def test_app_id_special_case_only_in_core_and_shell(self):
        write(self.root, "components/core_time/src/time.c", "\n".join([
            "int f(const char *app_id) {",
            '    // strcmp(app_id, "today")',
            '    if (strcmp(app_id, "today") == 0) return 1;',
            '    if (app_id == "custom") return 2;',
            "    return 0;",
            "}",
        ]))
        write(self.root, "components/apps/today/src/main.c",
              'int own(const char *app_id) { return app_id == "today"; }\n')
        self.assertEqual(check_boundaries.find_violations(self.root), [
            "components/core_time/src/time.c:3: forbidden pattern: APP id special-case",
            "components/core_time/src/time.c:4: forbidden pattern: APP id special-case",
        ])

    def test_forbidden_patterns_and_exclusions(self):
        write(self.root, "components/apps/today/src/patterns.c", "\n".join([
            '// luaL_newstate(); system("rm"); .dapp',
            '/* dlopen("x");',
            "   legacy_adapter */",
            '#include "app_sdk.h"',
            'static const char *p = "/api/v1/snapshot";',
            'static const char *h = "X-Bridge-Token";',
            'void f(void) { luaL_newstate(); system("x"); legacy_adapter(); }',
            'const char *e = "thing.dapp";',
            'void g(void) { install_app("x"); }',
            'void h(void) { existing_system(); }',
        ]))
        write(self.root, "components/apps/today/CMakeLists.txt", "\n".join([
            "# luaL_newstate() and .dapp",
            'idf_component_register(SRCS "src/main.c" REQUIRES app_sdk)',
        ]))
        for path in [
            "components/apps/today/test/test_main.c",
            "components/core_time/tests/test_time.c",
            "main/test_shell.c",
            "components/core_time/build/generated.c",
        ]:
            write(self.root, path, 'void x(void) { system("x"); luaL_newstate(); }\n')

        self.assertEqual(check_boundaries.find_violations(self.root), [
            "components/apps/today/src/patterns.c:5: forbidden pattern: legacy control-plane endpoint",
            "components/apps/today/src/patterns.c:6: forbidden pattern: legacy bridge token",
            "components/apps/today/src/patterns.c:7: forbidden pattern: Lua runtime API",
            "components/apps/today/src/patterns.c:7: forbidden pattern: dynamic loading or command execution",
            "components/apps/today/src/patterns.c:7: forbidden pattern: legacy adapter",
            "components/apps/today/src/patterns.c:8: forbidden pattern: runtime APP package (.dapp)",
            "components/apps/today/src/patterns.c:9: forbidden pattern: runtime APP installation",
        ])

    def test_cli_rejects_non_directory_root(self):
        code, out, err = run_main(
            check_boundaries, ["--repo-root", str(self.root / "missing")]
        )
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)

    def test_cli_returns_2_for_non_utf8_source(self):
        write(
            self.root, "components/apps/today/src/main.c", ""
        ).write_bytes(b"\xff")
        code, out, err = run_main(check_boundaries, ["--repo-root", str(self.root)])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
