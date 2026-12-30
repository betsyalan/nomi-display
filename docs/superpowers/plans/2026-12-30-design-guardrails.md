# 设计门禁与追溯基础 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-30），并按 `executing-plans` 本地内联完成；结果见设计门禁状态文档与 git 历史。
> 最终评审修正（2026-12-30）：PR 范围改为 base/head 的 merge-base（见 10 §5）；`run_all` 传播子检查 exit 2（见 10 §4.6）；范围选择抽为可测试的 `scripts/checks/ci_range.py`。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；不得改用 subagent-driven-development，除非用户另行明确授权。

**Goal:** 落地 10 号设计中的设计门禁基础：可独立运行的链接、图表、边界、追溯、设计同步检查脚本，脚本自身的 unittest，本地聚合入口、追溯表格式与 CI 工作流。

**Architecture:** 每个检查脚本是无网络、只读、仅用 Python 3 标准库的独立 CLI，提供可测试的 `find_violations(repo_root)` 与 `main(argv)`；`run_all.py` 以子进程按固定顺序执行五个检查并汇总结果。脚本测试用临时目录夹具和临时 git 仓库验证，随后由 GitHub Actions 运行同一入口；本计划不实现任何固件、管理中心或 APP 产品代码。

**Tech Stack:** Python 3（标准库：`argparse`、`csv`、`pathlib`、`re`、`subprocess`、`tempfile`、`unittest`、`xml.etree.ElementTree`）、Git、GitHub Actions（`actions/checkout@v4`、`actions/setup-python@v5`，CI Python 3.12）。

**Spec:** [10-自动化门禁与追溯设计](../../design/10-自动化门禁与追溯设计.md)、[09-开发流程与设计同步规范](../../design/09-开发流程与设计同步规范.md)、[07-测试与验收规范](../../design/07-测试与验收规范.md)、[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md)、[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md)

## Global Constraints

- 只实现门禁脚本、测试、追溯表格式与 CI；不创建 `components/`、`main/`、固件或管理中心代码。
- 所有脚本仅用 Python 3 标准库；不访问网络、不读取凭据、不修改被检查仓库；同一输入输出确定。临时文件只能由测试/CI 在仓库外或 `.gitignore` 之外的临时目录创建。
- 所有脚本接受 `--repo-root`（默认 `.`），目标不是目录时向 stderr 输出 `error: not a directory: <path>` 并退出 2；违规退出 1；通过退出 0。参数缺失由 `argparse` 退出 2。
- 违规输出格式：`<repo-relative-posix-path>:<line>: <reason>`；无行号的文件级问题省略 `:<line>`；输出按路径、数字行号、原因排序。通过时 stdout 精确输出 `OK: <check name>`；失败时只输出违规行，不输出 `OK`。
- 脚本不得用 `shell=True`；git 与子进程参数使用列表传递。检查脚本不写文件。
- `check_boundaries.py` 的依赖规则以 01 ARC-01/02、02 §9 为准：`core_*` 禁止 `app_sdk`/`app_shell`/`apps/`；`main/app_shell` 允许 `app_sdk`、Core 公开头与 `app_registry`，禁止 `apps/`。此规则已在计划的准备提交中同步修正 10 §4.1，不得回退。
- 注释中的讨论不算违规，字符串中的旧端点/令牌/`.dapp` 等必须算违规；CMake 的 `#` 注释同样不算违规。
- 新文档、测试、CI 不含密钥、令牌、密码、真实用户数据或旧项目工作名；测试专用路径使用 `example.invalid` 邮箱。
- 所有测试必须先写并实际运行看到 RED，再写最小实现；不得删除或放宽断言来让测试变绿。完成前必须用新鲜命令输出满足 `verification-before-completion`。

## Review Focus

1. **注释与字符串** — 注释里提到 Lua、`.dapp`、legacy adapter 不应让门禁失败；但真实字符串包含旧端点 `/api/v1/snapshot` 或 `X-Bridge-Token` 必须失败。由 Task 3 的 `test_forbidden_patterns_and_exclusions` 固定。
2. **app_shell 依赖** — `main/app_shell` include `app_sdk` 必须通过，include `apps/today/...` 必须失败；`core_*` include 任一个都必须失败。由 Task 3 的 `test_core_and_shell_includes` 固定。
3. **删除/重命名** — 删除设计文档不能充当同步证据；设计文档重命名（删除+新增）可以；代码重命名仍触发同步要求。由 Task 5 的删除、重命名用例固定。
4. **PR 正文与豁免** — PR 正文不得被 shell 直接插值；无理由、只有破折号、大小写不符的 `Design-Impact` 不能豁免；合法中文理由与 Unicode 破折号可以通过。由 Task 5 的豁免用例和 Task 7 的工作流内容测试固定。
5. **坏输入不能静默通过** — 不存在的 repo root、非法 SVG/XML、非法 CSV、非法 git ref 必须明确失败并给出 0/1/2 语义。由 Tasks 1–6 的 CLI/坏输入用例与 fixture 覆盖。

## File Structure

- Create `scripts/tests/support.py` — 测试共用工具：临时仓库写文件、git 初始化/提交、捕获 `main()` 输出。
- Create `scripts/tests/test_check_links.py` / `scripts/checks/check_links.py` — Markdown 相对链接与图片检查。
- Create `scripts/tests/test_check_diagrams.py` / `scripts/checks/check_diagrams.py` — SVG XML 与同名 PNG 成对检查。
- Create `scripts/tests/test_check_boundaries.py` / `scripts/checks/check_boundaries.py` — include/CMake 依赖边界、Core/Shell APP id 特判、禁止模式。
- Create `scripts/tests/test_check_traceability.py` / `scripts/checks/check_traceability.py` — CSV 结构、引用、状态检查。
- Create `docs/design/traceability/README.md`、`docs/design/traceability/guardrails.csv` — 追溯表格式与诚实标记为 `planned` 的初始行。
- Create `scripts/tests/test_check_docs_sync.py` / `scripts/checks/check_docs_sync.py` — 代码变更与设计文档/显式豁免的同步检查。
- Create `scripts/tests/test_run_all.py` / `scripts/checks/run_all.py` — 固定顺序聚合五个检查。
- Create `scripts/tests/test_workflow.py`、`.github/workflows/design-guards.yml` — CI 工作流及其内容守卫测试。
- Modify `docs/design/10-自动化门禁与追溯设计.md`、`docs/design/09-开发流程与设计同步规范.md`、`docs/design/README.md`、`docs/CONTEXT_HANDOFF.md` — Task 8 在实现验证后更新落地状态与入口；规划阶段只加入 09/10 索引与待评审计划状态。

---

### Task 1: Markdown 链接检查与测试基础设施

**Files:**
- Create: `scripts/tests/support.py`
- Create: `scripts/tests/test_check_links.py`
- Create: `scripts/checks/check_links.py`

**Interfaces:**
- Consumes: 无。
- Produces: 其他测试使用的 `write(root, rel, text="") -> Path`、`init_git_repo(root) -> None`、`commit_all(root, message="fixture") -> str`、`run_main(module, argv) -> tuple[int, str, str]`；`check_links.find_violations(repo_root: Path) -> list[str]`、`check_links.main(argv: list[str] | None = None) -> int`。后续脚本遵循同一 `find_violations` / `main` 接口形态。

- [ ] **Step 1: 创建测试支持与失败测试**

写 `scripts/tests/support.py`：

- `write` 创建父目录并以 UTF-8 写入文本；
- `init_git_repo` 执行 `git init -q`，设置本地 `user.email=guard-tests@example.invalid` 与 `user.name=Guard Tests`；
- `commit_all` 执行 `git add -A`、`git commit -q -m <message>`，返回 `git rev-parse HEAD` 的 stdout.strip()；
- `run_main` 用 `contextlib.redirect_stdout/redirect_stderr` 捕获 `StringIO`，返回 `(module.main(argv), stdout, stderr)`。

写 `scripts/tests/test_check_links.py`：

```python
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_links
from support import run_main, write


class CheckLinksTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)

    def test_accepts_valid_links_images_anchors_and_external_urls(self):
        write(self.root, "docs/b.md", "# B\n")
        write(self.root, "docs/img/pic.png", "placeholder")
        write(self.root, "docs/a.md", "\n".join([
            "[ok](b.md#part)",
            "![img](img/pic.png)",
            "[web](https://example.invalid/x)",
            "[anchor](#local)",
            "[title](b.md \"Title\")",
        ]))
        code, out, err = run_main(check_links, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_links\n", ""))

    def test_ignores_links_in_code_fences_and_inline_code(self):
        write(self.root, "docs/real.md", "# Real\n")
        write(self.root, "docs/a.md", "\n".join([
            "```md",
            "[bad](fake1.md)",
            "```",
            "`[bad](fake2.md)` and [ok](real.md)",
        ]))
        self.assertEqual(check_links.find_violations(self.root), [])

    def test_reports_broken_links_with_path_and_line(self):
        write(self.root, "docs/a.md", "\n".join([
            "# Doc",
            "[x](missing.md)",
            "![y](missing.png)",
        ]))
        self.assertEqual(check_links.find_violations(self.root), [
            "docs/a.md:2: broken link: missing.md",
            "docs/a.md:3: broken link: missing.png",
        ])
        code, out, err = run_main(check_links, ["--repo-root", str(self.root)])
        self.assertEqual(code, 1)
        self.assertIn("docs/a.md:2: broken link: missing.md", out)
        self.assertEqual(err, "")

    def test_cli_rejects_non_directory_root(self):
        missing = self.root / "missing"
        code, out, err = run_main(check_links, ["--repo-root", str(missing)])
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_links.py' -v`
Expected: FAIL/ERROR，原因是 `scripts/checks/check_links.py` 尚未存在（`ModuleNotFoundError` 或导入失败），不是断言通过。

- [ ] **Step 3: 实现 `check_links.py`**

- 扫描存在的 `README.md`、`AGENTS.md`，以及 `docs/**/*.md`，按相对路径排序。
- 忽略围栏代码块（去除缩进后以 ```` ``` ```` 或 `~~~` 开头的行切换状态）和行内反引号代码；保留原行号。
- 用以下正则提取目标，删除目标两端 `< >`，忽略空目标、`http://`、`https://`、`mailto:` 和 `#` 开头目标：

```python
r'!?\[[^\]]*\]\((<[^>]+>|[^)\s]+)(?:\s+"[^"]*")?\)'
```

  `test_ignores_links_in_code_fences_and_inline_code` 的围栏与行内样例必须通过。
- 相对目标按 `#` 截断片段，以链接所在文件的父目录解析并检查 `exists()`；目标可以是目录。每个不存在目标生成 `f"{rel}:{line}: broken link: {raw_target}"`，其中 `rel` 是仓库根相对 POSIX 路径，`raw_target` 不含 `< >` 但保留片段。
- `main(argv=None)` 使用 `argparse` 添加 `--repo-root`（默认 `.`）；先验证是目录，再调用 `find_violations`。无违规打印 `OK: check_links`；有违规逐行打印并返回 1。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_links.py' -v`
Expected: PASS，0 failures/errors。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（当前只有本任务的测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/support.py scripts/tests/test_check_links.py scripts/checks/check_links.py
git commit -m "feat: add Markdown link checker"
```

---

### Task 2: SVG/PNG 图表检查

**Files:**
- Create: `scripts/tests/test_check_diagrams.py`
- Create: `scripts/checks/check_diagrams.py`

**Interfaces:**
- Consumes: 无（测试使用 Task 1 的 `support`）。
- Produces: `check_diagrams.find_violations(repo_root: Path) -> list[str]`、`check_diagrams.main(argv: list[str] | None = None) -> int`。

- [ ] **Step 1: 写失败测试**

`scripts/tests/test_check_diagrams.py`：

```python
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_diagrams
from support import run_main, write

SVG = '<svg xmlns="http://www.w3.org/2000/svg"/>\n'


class CheckDiagramsTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)

    def test_accepts_parseable_svg_with_sibling_png(self):
        write(self.root, "docs/design/diagrams/a.svg", SVG)
        write(self.root, "docs/design/diagrams/a.png", "placeholder")
        write(self.root, "docs/apps/today/ui/explorations/b.svg", SVG)
        write(self.root, "docs/apps/today/ui/explorations/b.png", "placeholder")
        code, out, err = run_main(check_diagrams, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_diagrams\n", ""))

    def test_reports_invalid_xml_and_missing_png(self):
        write(self.root, "docs/design/diagrams/bad.svg", "<svg")
        write(self.root, "docs/design/diagrams/bad.png", "placeholder")
        write(self.root, "docs/design/diagrams/missing.svg", SVG)
        write(self.root, "docs/apps/today/ui/missing.svg", SVG)
        self.assertEqual(check_diagrams.find_violations(self.root), [
            "docs/apps/today/ui/missing.svg: missing sibling PNG",
            "docs/design/diagrams/bad.svg: invalid SVG XML",
            "docs/design/diagrams/missing.svg: missing sibling PNG",
        ])

    def test_cli_rejects_non_directory_root(self):
        code, out, err = run_main(
            check_diagrams, ["--repo-root", str(self.root / "missing")]
        )
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_diagrams.py' -v`
Expected: FAIL/ERROR，`check_diagrams` 尚未实现。

- [ ] **Step 3: 实现 `check_diagrams.py`**

- 扫描 `docs/design/diagrams/**/*.svg` 与 `docs/apps/*/ui/**/*.svg`（含 `ui/explorations/` 等嵌套目录），按仓库相对路径排序。
- 用 `xml.etree.ElementTree.parse` 解析；`ParseError` 生成 `<rel>: invalid SVG XML`。
- 同名 `.png` 不存在时生成 `<rel>: missing sibling PNG`；只检查存在性，不验证 PNG 内容。
- 同一文件若同时 XML 非法且缺 PNG，两条都报告；单文件内先 XML 后 PNG，最终按路径/原因排序。
- 实现 `main` 的统一 CLI 约定（`--repo-root`、错误退出 2、成功 `OK: check_diagrams`、违规退出 1）。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_diagrams.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（Tasks 1–2 全部测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/test_check_diagrams.py scripts/checks/check_diagrams.py
git commit -m "feat: add SVG and PNG diagram checker"
```

---

### Task 3: 组件边界与禁止模式检查

**Files:**
- Create: `scripts/tests/test_check_boundaries.py`
- Create: `scripts/checks/check_boundaries.py`

**Interfaces:**
- Consumes: 无（测试使用 `support`）。
- Produces: `check_boundaries.find_violations(repo_root: Path) -> list[str]`、`check_boundaries.main(argv: list[str] | None = None) -> int`。

**Violation reasons（测试依赖这些精确字符串）:**
- `APP forbidden include: <include>`
- `Core forbidden include: <include>`
- `app_shell forbidden include: <include>`
- `APP depends on another APP component: <token>`
- `forbidden pattern: Lua runtime API`
- `forbidden pattern: runtime APP package (.dapp)`
- `forbidden pattern: runtime APP installation`
- `forbidden pattern: legacy control-plane endpoint`
- `forbidden pattern: legacy bridge token`
- `forbidden pattern: legacy adapter`
- `forbidden pattern: dynamic loading or command execution`
- `forbidden pattern: APP id special-case`

- [ ] **Step 1: 写失败测试**

`scripts/tests/test_check_boundaries.py`：

```python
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


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_boundaries.py' -v`
Expected: FAIL/ERROR，`check_boundaries` 尚未实现。

- [ ] **Step 3: 实现 `check_boundaries.py`**

- **扫描文件**：递归 `components/**`、`main/**`；只处理扩展名 `.c/.h/.cc/.cpp/.cxx/.hpp`、文件名 `CMakeLists.txt` 或扩展名 `.cmake`。跳过路径分段为 `.git`/`build`/`managed_components`/`test`/`tests` 的文件，以及 basename 以 `test_` 开头或 stem 以 `_test` 结尾的文件。对 C/C++ 文件去除 C 风格注释但保留字符串字面量；对 CMake 只去除首个非空白 `#` 到行尾的注释。去注释必须保留换行，以便行号准确。
- **include 解析**：识别 `^\s*#\s*include\s*[<"]([^>"]+)[>"]`；include 字符串统一把 `\` 改为 `/`，去除前导 `./`。行号按所属行确定。
- **APP 规则**（`components/apps/<own>/`）：
  - 若 include 含 `(?:^|/)apps/([^/]+)/` 且捕获 id 不等于 `<own>`，违规；
  - 将 include 依次相对当前文件父目录、`<repo>/components` 解析；任一解析结果位于 `components/apps/<other>/`、`components/app_shell/`、`components/core_control/`（other 不等于 own）时违规；解析不到文件时仍按字符串中的 `apps/<other>/`、`app_shell/`、`core_control/` 判定，覆盖 `#include "app_shell/shell.h"` 这类未创建目标的测试；
  - 解析 `REQUIRES`/`PRIV_REQUIRES` 后的参数 token，遇到 `)` 或下一 CMake 关键字停止；token 等于其他 APP id、`app_<other>` 或 `apps_<other>` 时违规。`app_sdk` 始终允许。token 中去除引号；依赖 token 行号按其在原文中的偏移计算。
- **Core/Shell 规则**：
  - 顶层组件名以 `core_` 开头的文件：include 字符串或解析目标出现 `app_sdk`、`app_shell`、`apps/`（含 `app_sdk.h`）即 `Core forbidden include`；
  - `main/app_shell/` 下的文件：include 出现 `apps/` 或解析目标落入 `components/apps/` 时 `app_shell forbidden include`；允许 `app_sdk`、`app_registry`、Core 公开头（必须由 Task 3 的 `test_core_and_shell_includes` 固定）；
  - 在两个范围（`core_*` 与 `main/app_shell`）内，对去注释文本匹配四种 APP id 特判形态：`strcmp/strncmp(app_id, "<id>")`、`strcmp/strncmp("<id>", app_id)`、`app_id ==/!= "<id>"`、`"<id>" ==/!= app_id`；`<id>` 仅 `today|custom|nomi|ai`。APP 自身文件不应用此规则。
- **禁止模式**（所有扫描文件，去注释后的文本；C/C++ 字符串保留）：
  - `r"\blua(?:L_|_)[A-Za-z0-9_]*"` → Lua runtime API；
  - `r"\.dapp\b"` → runtime APP package (.dapp)；
  - `r"\b(?:install_app|upload_app|uninstall_app|app_install|app_upload|app_store)\s*\("` → runtime APP installation；
  - `r"/api/v1/snapshot\b"` → legacy control-plane endpoint；
  - `r"X-Bridge-Token\b"` → legacy bridge token；
  - `r"\blegacy_(?:adapter|bridge)\b"` → legacy adapter；
  - `r"\b(?:dlopen|popen|execve|execvp|system)\s*\("` → dynamic loading or command execution。
  字符串中的上述模式必须命中，注释中的必须忽略；`existing_system(` 不得命中。禁止模式与 include 违规同文件同时报告；最终按路径、数字行号、原因排序。
- `main` 遵循统一 CLI 约定，成功输出 `OK: check_boundaries`。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_boundaries.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（Tasks 1–3 全部测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/test_check_boundaries.py scripts/checks/check_boundaries.py
git commit -m "feat: add component boundary checker"
```

---

### Task 4: 追溯表格式、初始数据与校验脚本

**Files:**
- Create: `docs/design/traceability/README.md`
- Create: `docs/design/traceability/guardrails.csv`
- Create: `scripts/tests/test_check_traceability.py`
- Create: `scripts/checks/check_traceability.py`

**Interfaces:**
- Consumes: 无（测试使用 `support`）。
- Produces: `check_traceability.find_violations(repo_root: Path) -> list[str]`、`check_traceability.main(argv: list[str] | None = None) -> int`；固定 CSV 列 `id,kind,title,design_ref,test_ref,status,notes`。

- [ ] **Step 1: 创建追溯表格式与初始行**

`docs/design/traceability/README.md` 必须写明：

- 依据 09/10；每个 `.csv` 使用固定表头 `id,kind,title,design_ref,test_ref,status,notes`；
- `id` 唯一且非空；`kind` 只能是 `requirement`/`design`/`test`；`status` 只能是 `planned`/`implemented`/`deferred`；
- `design_ref` 是以 `;` 分隔的仓库根相对路径，每个都必须存在；`test_ref` 是测试 ID 或测试文件路径；`status=implemented` 时 `test_ref` 必须非空且不是 `TBD`/`TODO`/`-`；
- `planned` 不是“已覆盖”；`guardrails.csv` 只登记基础静态门禁的 3 个条款，完整依赖矩阵、构建/契约、秘密扫描、资源和真机检查仍待后续计划。

`docs/design/traceability/guardrails.csv` 内容必须为以下 3 行数据（UTF-8、逗号分隔、字段不加引号）加表头：

```csv
id,kind,title,design_ref,test_ref,status,notes
T-STATIC-01,test,头文件与依赖边界,docs/design/07-测试与验收规范.md;docs/design/01-系统架构与线程模型.md;docs/design/02-App框架与SDK规范.md,scripts/tests/test_check_boundaries.py,planned,基础静态检查由设计门禁计划实现；完整依赖矩阵与构建检查后续补全
T-STATIC-02,test,无具体 APP 业务分支,docs/design/07-测试与验收规范.md;docs/design/01-系统架构与线程模型.md,scripts/tests/test_check_boundaries.py,planned,基础静态检查由设计门禁计划实现
T-STATIC-04,test,禁止模式扫描,docs/design/07-测试与验收规范.md,scripts/tests/test_check_boundaries.py,planned,基础静态检查由设计门禁计划实现；秘密扫描不在本次范围
```

- [ ] **Step 2: 写失败测试**

`scripts/tests/test_check_traceability.py`：

```python
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_traceability
from support import run_main, write

HEADER = "id,kind,title,design_ref,test_ref,status,notes\n"


class CheckTraceabilityTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        write(self.root, "docs/design/01.md", "# Design\n")

    def write_table(self, rows, header=HEADER):
        write(self.root, "docs/design/traceability/registry.csv", header + "".join(rows))

    def test_accepts_valid_implemented_and_planned_rows(self):
        write(self.root, "docs/apps/today/README.md", "# Today\n")
        self.write_table([
            "REQ-1,requirement,已实现需求,docs/design/01.md;docs/apps/today/README.md,tests/test_x.py,implemented,ok\n",
            "REQ-2,design,计划需求,docs/design/01.md,,planned,\n",
        ])
        code, out, err = run_main(check_traceability, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_traceability\n", ""))

    def test_reports_duplicate_invalid_fields_missing_paths_and_bad_test_refs(self):
        cases = [
            ("invalid kind", "REQ-1,other,标题,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: invalid kind: other"),
            ("invalid status", "REQ-1,requirement,标题,docs/design/01.md,tests/x.py,done,\n",
             "docs/design/traceability/registry.csv:2: invalid status: done"),
            ("missing title", "REQ-1,requirement,,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: missing title"),
            ("missing id", ",requirement,标题,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: missing id"),
            ("missing design ref", "REQ-1,requirement,标题,docs/design/missing.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: design_ref not found: docs/design/missing.md"),
            ("implemented without test", "REQ-1,requirement,标题,docs/design/01.md,,implemented,\n",
             "docs/design/traceability/registry.csv:2: implemented entry requires test_ref"),
            ("implemented with TBD", "REQ-1,requirement,标题,docs/design/01.md,TBD,implemented,\n",
             "docs/design/traceability/registry.csv:2: implemented entry requires test_ref"),
        ]
        for name, row, expected in cases:
            with self.subTest(name=name):
                self.write_table([row])
                self.assertEqual(check_traceability.find_violations(self.root), [expected])

        self.write_table([
            "REQ-1,requirement,标题,docs/design/01.md,,planned,\n",
            "REQ-1,requirement,标题,docs/design/01.md,,planned,\n",
        ])
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability/registry.csv:3: duplicate id: REQ-1",
        ])

    def test_reports_bad_header(self):
        self.write_table(["REQ-1,requirement,标题,docs/design/01.md,,planned,\n"],
                         header="id,kind,title,design_ref,test_ref,status\n")
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability/registry.csv:1: invalid header; expected id,kind,title,design_ref,test_ref,status,notes",
        ])

    def test_reports_missing_directory_or_csv(self):
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability: missing traceability directory",
        ])
        write(self.root, "docs/design/traceability/README.md", "# Traceability\n")
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability: no CSV files",
        ])

    def test_cli_rejects_non_directory_root(self):
        code, out, err = run_main(
            check_traceability, ["--repo-root", str(self.root / "missing")]
        )
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)


if __name__ == "__main__":
    unittest.main()
```

注意：本测试用 fixture 中的 `docs/design/01.md` 只是临时文件，不是仓库真实路径，不要因此修改真实文档。

- [ ] **Step 3: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_traceability.py' -v`
Expected: FAIL/ERROR，`check_traceability` 尚未实现。真实仓库里的追溯 CSV 还未被本 fixture 测试调用。

- [ ] **Step 4: 实现 `check_traceability.py`**

- `docs/design/traceability` 不存在 → 仅返回 `docs/design/traceability: missing traceability directory`；存在但无 `.csv` → 仅返回 `docs/design/traceability: no CSV files`。`.csv` 按路径排序。
- 读取 CSV 用 `utf-8`、`newline=""`、`csv.reader`；表头必须严格等于七列（去 BOM 不算必须）；否则在该 CSV 第 1 行返回 `invalid header; expected id,kind,title,design_ref,test_ref,status,notes`，不继续解析该文件。
- 只有表头、没有数据行的 CSV 是合法的（`test_run_all.py` 用它构造最小通过夹具）。
- 每个数据行从行号 2 起。校验 `id`、`title`、`kind`、`status`；`design_ref` 至少一个，按 `;` 分割并 trim，每个 `Path.is_absolute()` 或解析后离开仓库根即 `design_ref outside repository: <ref>`，不存在即 `design_ref not found: <ref>`；`status=implemented` 时 `test_ref.strip().lower()` 不得为空或在 `{"tbd", "todo", "-"}`；重复 id 从第二行起报 `duplicate id: <id>`。同一行所有可识别错误都报告，最终按路径/数字行号/原因排序。
- 成功 `OK: check_traceability`；CLI 约定同前。`test_ref` 不做存在性检查（可能是尚未新建的测试 ID/路径）。

- [ ] **Step 5: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_traceability.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（Tasks 1–4 全部测试）。

- [ ] **Step 6: Commit**

```bash
git add docs/design/traceability/README.md docs/design/traceability/guardrails.csv scripts/tests/test_check_traceability.py scripts/checks/check_traceability.py
git commit -m "feat: add design traceability format and checker"
```

---

### Task 5: 设计同步检查（git 变更范围）

**Files:**
- Create: `scripts/tests/test_check_docs_sync.py`
- Create: `scripts/checks/check_docs_sync.py`

**Interfaces:**
- Consumes: 无（测试使用 Task 1 的 `support`）。
- Produces: `check_docs_sync.DocsSyncError(RuntimeError)`、`check_docs_sync.is_code_path(path: str) -> bool`、`check_docs_sync.find_violations(repo_root: Path, base: str, head: str, pr_body: str | None = None) -> list[str]`、`check_docs_sync.main(argv: list[str] | None = None) -> int`。

- [ ] **Step 1: 写失败测试**

`scripts/tests/test_check_docs_sync.py`：

```python
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_docs_sync
from support import commit_all, init_git_repo, run_main, write

MSG = ('design sync required: code changed without docs/design or docs/apps update '
       'or "Design-Impact: none — <reason>" exemption: ')


class CheckDocsSyncTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp_root = Path(self._tmp.name)

    def new_repo(self, name="repo"):
        root = self.tmp_root / name
        root.mkdir(parents=True)
        init_git_repo(root)
        write(root, "README.md", "# Fixture\n")
        return root

    def test_code_path_definition(self):
        expected_true = [
            "components/apps/today/src/main.c",
            "components/apps/today/include/today.h",
            "main/app_shell/shell.c",
            "components/core_time/CMakeLists.txt",
            "components/core_time/extra.cmake",
            "main/a.cpp",
            "components/apps/today/src/a.hpp",
        ]
        expected_false = [
            "docs/design/01.md",
            "scripts/tests/test_x.py",
            "components/apps/today/test/test_main.c",
            "components/apps/today/tests/main.h",
            "components/apps/today/src/main_test.c",
            "main/test_shell.c",
            "components/core_time/build/generated.c",
            "sdkconfig.defaults",
            "components/core_time/README.md",
        ]
        for path in expected_true:
            with self.subTest(path=path):
                self.assertTrue(check_docs_sync.is_code_path(path))
        for path in expected_false:
            with self.subTest(path=path):
                self.assertFalse(check_docs_sync.is_code_path(path))

    def test_code_change_requires_design_doc_or_valid_exemption(self):
        root = self.new_repo()
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x;\n")
        head = commit_all(root, "code only")
        expected = [MSG + "components/apps/today/src/main.c"]
        self.assertEqual(check_docs_sync.find_violations(root, base, head), expected)
        self.assertEqual(check_docs_sync.find_violations(
            root, base, head, pr_body="Summary\n\nDesign-Impact: none — 仅调整内部变量\n"
        ), [])

        for body in [
            "Design-Impact: none —\n",
            "Design-Impact: none\n",
            "Design-Impact: none —   \n",
            "design-impact: none — reason\n",
            "Design-Impact: 无\n",
        ]:
            with self.subTest(body=body):
                self.assertEqual(check_docs_sync.find_violations(root, base, head, pr_body=body), expected)

    def test_updated_design_or_app_doc_satisfies_sync(self):
        for name, doc in [
            ("design-doc", "docs/design/01-架构.md"),
            ("app-doc", "docs/apps/today/UI设计.md"),
        ]:
            with self.subTest(doc=doc):
                root = self.new_repo(name)
                base = commit_all(root, "base")
                write(root, "components/apps/today/src/main.c", "int x;\n")
                write(root, doc, "# Updated design\n")
                head = commit_all(root, "code and design")
                self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_deleting_design_doc_does_not_count_as_sync(self):
        root = self.new_repo()
        write(root, "components/apps/today/src/main.c", "int x;\n")
        write(root, "docs/design/01-架构.md", "# Design\n")
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x = 1;\n")
        (root / "docs/design/01-架构.md").unlink()
        head = commit_all(root, "code and delete design")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [
            MSG + "components/apps/today/src/main.c",
        ])

    def test_test_files_and_test_dirs_do_not_trigger_code_sync(self):
        root = self.new_repo()
        base = commit_all(root, "base")
        write(root, "components/apps/today/test/test_main.c", "int x;\n")
        write(root, "main/test_shell.c", "int y;\n")
        write(root, "components/core_time/tests/main.h", "int z;\n")
        head = commit_all(root, "tests only")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_code_rename_triggers_and_design_doc_rename_counts(self):
        root = self.new_repo("code-rename")
        write(root, "components/apps/today/src/old.c", "int x;\n")
        base = commit_all(root, "base")
        (root / "components/apps/today/src/old.c").rename(root / "components/apps/today/src/new.c")
        head = commit_all(root, "rename code")
        self.assertEqual(len(check_docs_sync.find_violations(root, base, head)), 1)
        msg = check_docs_sync.find_violations(root, base, head)[0]
        self.assertIn("old.c", msg)
        self.assertIn("new.c", msg)

        root = self.new_repo("design-rename")
        write(root, "components/apps/today/src/main.c", "int x;\n")
        write(root, "docs/design/old.md", "# Old\n")
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x = 1;\n")
        (root / "docs/design/old.md").rename(root / "docs/design/new.md")
        head = commit_all(root, "code and rename design")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_cli_returns_2_for_invalid_git_ref(self):
        root = self.new_repo()
        write(root, "README.md", "# Changed\n")
        commit_all(root, "head")
        code, out, err = run_main(check_docs_sync, [
            "--repo-root", str(root), "--base", "no-such-ref", "--head", "HEAD"
        ])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)

    def test_cli_returns_2_for_missing_pr_body_file(self):
        root = self.new_repo()
        head = commit_all(root, "head")
        code, out, err = run_main(check_docs_sync, [
            "--repo-root", str(root), "--base", head, "--head", head,
            "--pr-body-file", str(root / "missing.md"),
        ])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_docs_sync.py' -v`
Expected: FAIL/ERROR，`check_docs_sync` 尚未实现。

- [ ] **Step 3: 实现 `check_docs_sync.py`**

- **`is_code_path(path: str) -> bool`**：POSIX 路径限定在 `components/` 或 `main/`；文件名为 `CMakeLists.txt` 或扩展名为 `.c/.h/.cc/.cpp/.cxx/.hpp/.cmake`；排除任一段为 `.git`/`build`/`managed_components`/`test`/`tests`，以及 basename 以 `test_` 开头或 stem 以 `_test` 结尾。`sdkconfig.defaults`、`partitions.csv` 本计划暂不纳入（后续计划扩展，需先更新 10）。
- **文档判定**：路径以 `docs/design/` 或 `docs/apps/` 开头且后缀 `.md`。只把 git 状态不是 `D` 的新增/修改/重命名/类型变更视为同步证据；删除不算。代码路径删除、重命名（`--no-renames` 下旧路径 D、新路径 A）都算代码变更。
- **git 调用**：`subprocess.run(["git", "-C", str(repo_root), "diff", "--name-status", "--no-renames", base, head, "--"], capture_output=True, text=True, check=True)`。非 git 仓库、无效 ref、非目录根等 `CalledProcessError`/`OSError` 转为 `DocsSyncError`；CLI 捕获后向 stderr 输出 `error: <message>` 并返回 2。使用 `--no-renames` 是有意的，确保重命名在两侧都被看到。
- **PR 正文**：无论是否有代码变更，都先读取 `--pr-body-file` 指定的 UTF-8 全文；文件无法读取即退出 2。豁免必须逐行 `.strip()` 后匹配 `re.compile(r"^Design-Impact:\s*none\s*[—–-]\s*(\S.*)$")`；仅这三个破折号字符、大小写严格为 `Design-Impact`、理由必须非空。空理由、普通连字符缺理由、大小写不符均不豁免。合法的 `pr_body` 同时有代码+文档更新也通过。
- **判定顺序**：无代码变更 → `[]`；有代码变更且有非删除设计/APP 文档 → `[]`；否则有合法豁免 → `[]`；否则一条违规：`design sync required: code changed without docs/design or docs/apps update or "Design-Impact: none — <reason>" exemption: <逗号+空格分隔的排序代码路径>`。UI 文档是否“内容充分”不由脚本判断。
- **CLI**：`--repo-root` 默认 `.`；`--base`、`--head` 必填；`--pr-body-file` 可选；成功打印 `OK: check_docs_sync`，违规逐行打印并退出 1；其它环境错误退出 2。`main` 内不得用 shell，PR 正文只作为数据传入。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_check_docs_sync.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（Tasks 1–5 全部测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/test_check_docs_sync.py scripts/checks/check_docs_sync.py
git commit -m "feat: add design sync gate"
```

---

### Task 6: 聚合入口 `run_all.py`

**Files:**
- Create: `scripts/tests/test_run_all.py`
- Create: `scripts/checks/run_all.py`

**Interfaces:**
- Consumes: 五个检查脚本及其 CLI：`check_links.py`、`check_diagrams.py`、`check_boundaries.py`、`check_traceability.py`、`check_docs_sync.py`；`support` 的 git 工具；`check_traceability` 的 CSV 表头。
- Produces: `run_all.main(argv: list[str] | None = None) -> int`；CLI `--repo-root`、必填 `--base`/`--head`、可选 `--pr-body-file`。

- [ ] **Step 1: 写失败测试**

`scripts/tests/test_run_all.py`：

```python
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import run_all
from support import commit_all, init_git_repo, run_main, write

HEADER = "id,kind,title,design_ref,test_ref,status,notes\n"


class RunAllTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name) / "repo"
        self.root.mkdir()
        init_git_repo(self.root)
        write(self.root, "README.md", "# Fixture\n")
        write(self.root, "docs/design/README.md", "# Design\n")
        write(self.root, "docs/design/traceability/registry.csv", HEADER)

    def run_all_on(self, base, head):
        return run_main(run_all, [
            "--repo-root", str(self.root), "--base", base, "--head", head,
        ])

    def test_reports_all_five_checks_pass(self):
        sha = commit_all(self.root, "clean")
        code, out, err = self.run_all_on(sha, sha)
        self.assertEqual(code, 0)
        self.assertEqual(err, "")
        self.assertIn("OK: 5 checks passed", out)
        self.assertEqual(out.count("OK: 5 checks passed"), 1)

    def test_aggregates_multiple_failures(self):
        base = commit_all(self.root, "clean")
        write(self.root, "docs/design/broken.md", "[x](missing.md)\n")
        write(self.root, "docs/design/diagrams/bad.svg", "<svg")
        head = commit_all(self.root, "broken")
        code, out, err = self.run_all_on(base, head)
        self.assertEqual(code, 1)
        self.assertIn("FAIL check_links.py (exit 1)", out)
        self.assertIn("FAIL check_diagrams.py (exit 1)", out)
        self.assertIn("docs/design/broken.md:1: broken link: missing.md", out)
        self.assertIn("docs/design/diagrams/bad.svg: invalid SVG XML", out)
        self.assertIn(
            "FAILED: 2 of 5 checks failed: check_links.py, check_diagrams.py", out
        )

    def test_missing_repo_root_returns_2(self):
        code, out, err = run_main(run_all, [
            "--repo-root", str(self.root / "missing"), "--base", "a", "--head", "b",
        ])
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_run_all.py' -v`
Expected: FAIL/ERROR，`run_all` 尚未实现。

- [ ] **Step 3: 实现 `run_all.py`**

- 固定顺序及子进程参数：
  1. `check_links.py --repo-root <root>`
  2. `check_diagrams.py --repo-root <root>`
  3. `check_boundaries.py --repo-root <root>`
  4. `check_traceability.py --repo-root <root>`
  5. `check_docs_sync.py --repo-root <root> --base <base> --head <head>`，若给 `--pr-body-file` 则追加该参数。
- 脚本路径基于 `Path(__file__).resolve().parent`，Python 用 `sys.executable`；参数用列表，`cwd=<repo_root>`，`capture_output=True, text=True, check=False`。执行完全部五项后再汇总，不在第一个失败处停止。
- 先验证 `--repo-root` 是目录，否则 stderr `error: not a directory: <path>` 并返回 2；必填参数缺失由 `argparse` 退出 2。
- 每个子检查：退出码 0 不打印其 `OK` 行；非 0 打印 `FAIL <script> (exit <code>)`，再原样打印子进程非空 stdout（strip 尾随换行后）和 stderr（若有）。汇总：全部 0 打印 `OK: 5 checks passed` 返回 0；否则打印 `FAILED: <n> of 5 checks failed: <按固定顺序逗号分隔失败脚本>` 并返回 1（即使子进程退出 2 也按 10 §4.6 归为聚合失败 1，但保留其输出和 `(exit 2)` 标签）。不得吞掉子进程错误。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_run_all.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（Tasks 1–6 全部测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/test_run_all.py scripts/checks/run_all.py
git commit -m "feat: add aggregate design guard runner"
```

---

### Task 7: GitHub Actions 工作流

**Files:**
- Create: `scripts/tests/test_workflow.py`
- Create: `.github/workflows/design-guards.yml`

**Interfaces:**
- Consumes: Task 6 的 `run_all.py` 与全部 unittest。
- Produces: `.github/workflows/design-guards.yml`，在 `pull_request` 与 `push` 到 `main` 时运行测试和门禁。

- [ ] **Step 1: 写失败测试**

`scripts/tests/test_workflow.py`：

```python
import unittest
from pathlib import Path

WORKFLOW = Path(__file__).resolve().parents[2] / ".github" / "workflows" / "design-guards.yml"


class DesignGuardsWorkflowTests(unittest.TestCase):
    def test_workflow_runs_tests_and_all_checks(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        required = [
            "name: design-guards",
            "pull_request:",
            "push:",
            "branches: [main]",
            "permissions:",
            "contents: read",
            "fetch-depth: 0",
            "python3 -m unittest discover -s scripts/tests -v",
            "scripts/checks/run_all.py",
            "--pr-body-file",
            "PR_BODY: ${{ github.event.pull_request.body }}",
            "git hash-object -t tree /dev/null",
        ]
        for item in required:
            with self.subTest(item=item):
                self.assertIn(item, text)

    def test_pr_body_is_not_directly_interpolated_into_shell(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertEqual(text.count("${{ github.event.pull_request.body }}"), 1)
        self.assertNotIn('"${{ github.event.pull_request.body }}"', text)
        self.assertIn('printf \'%s\' "$PR_BODY" > "$RUNNER_TEMP/pr-body.md"', text)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: 运行测试确认 RED**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_workflow.py' -v`
Expected: FAIL/ERROR，工作流文件尚不存在。

- [ ] **Step 3: 创建工作流**

`.github/workflows/design-guards.yml` 必须满足：

- `on`：`pull_request` 与 `push` 到 `main`；最小权限 `contents: read`；`fetch-depth: 0`；setup-python 3.12。
- 先运行 `python3 -m unittest discover -s scripts/tests -v`，再运行一次 `python3 scripts/checks/run_all.py`。
- 在 env 中安全接收 `PR_BASE_SHA`、`PR_HEAD_SHA`、`PUSH_BEFORE_SHA`、`PUSH_HEAD_SHA`、`PR_BODY`（分别来自 `github.event.pull_request.base.sha`、`github.event.pull_request.head.sha`、`github.event.before`、`github.sha`、`github.event.pull_request.body`）；**PR 正文绝不能直接嵌入 `run` 脚本表达式**。
- shell 选择 base/head：PR 使用 `PR_BASE_SHA`/`PR_HEAD_SHA`；push 使用 `PUSH_BEFORE_SHA`/`PUSH_HEAD_SHA`。若 base 为空或全 0：head 有父提交则 base 取其父，否则 base 取空树 `git hash-object -t tree /dev/null`。
- 用 `printf '%s' "$PR_BODY" > "$RUNNER_TEMP/pr-body.md"` 写临时文件，并通过 `--pr-body-file` 传给 `run_all.py`；即使 push 无 PR 正文也写空文件。shell 使用 `set -euo pipefail`。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: `python3 -m unittest discover -s scripts/tests -p 'test_workflow.py' -v`
Expected: PASS。

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS（全部脚本、聚合与工作流内容测试）。

- [ ] **Step 5: Commit**

```bash
git add scripts/tests/test_workflow.py .github/workflows/design-guards.yml
git commit -m "ci: add design guard workflow"
```

---

### Task 8: 更新落地状态、入口与全量验证

**Files:**
- Modify: `docs/design/10-自动化门禁与追溯设计.md`（状态、§2 状态列、§7）
- Modify: `docs/design/09-开发流程与设计同步规范.md`（§6）
- Modify: `docs/design/README.md`（文档地图加入追溯表入口）
- Modify: `docs/CONTEXT_HANDOFF.md`（当前状态/下一步）

**Interfaces:**
- Consumes: Tasks 1–7 的实现与测试；仓库中已有的 09/10 设计与计划入口。
- Produces: 与真实实现一致的文档状态；不新增产品行为。

- [ ] **Step 1: 同步设计状态（仅写真实已实现内容）**

- `10` 文件头状态改为 v1.0（已实施），§2 表格状态改为：链接/图表“已实现”、静态边界“已实现基础规则（完整依赖矩阵/构建检查后续）”、设计同步“已实现”、追溯“已实现结构与引用检查；覆盖完整性后续收紧”、构建/契约测试“未实现（后续计划）”、人工评审“流程已建立”。§7 替换为实际运行命令（unittest 与 `run_all.py`）、CI 文件路径，以及未覆盖清单：完整依赖矩阵、固件构建/契约、T-STATIC-03/05/06/07、秘密扫描、资源/真机；明确不得把本门禁当成 07 全部检查已实现。
- `09` §6 改为“脚本、unittest、CI、追溯表格式与初始行已落地；运行命令……；基础门禁仍不等于完整 T-STATIC 覆盖；后续子系统计划……”。保留“设计评审与用户确认不可省略”的表述。
- `docs/design/README.md` 文档地图加入 `docs/design/traceability/README.md` 行（仅在设计表存在后），并保持 09/10 已在索引中。
- `docs/CONTEXT_HANDOFF.md` 更新：设计门禁脚本/CI/追溯格式已实现并验证；写明运行命令；产品代码仍未开始；下一步仍按用户批准的计划先做框架。
- 不得把 `T-STATIC-01/02/04` 的追溯状态从 `planned` 改成 `implemented`，除非逐条确认覆盖了 07 的全部通过标准；初始表保持诚实。可以更新 notes 说明“基础脚本/CI 已落地但条款整体未完成”，但状态仍为 `planned`。

- [ ] **Step 2: 运行全量脚本测试**

Run: `python3 -m unittest discover -s scripts/tests -v`
Expected: PASS；完整读取输出，记录 failures/errors=0；任何失败/错误都先修复再继续。

- [ ] **Step 3: 提交文档同步**

```bash
git add docs/design/10-自动化门禁与追溯设计.md docs/design/09-开发流程与设计同步规范.md docs/design/README.md docs/CONTEXT_HANDOFF.md
git commit -m "docs: record design guard implementation status"
```

- [ ] **Step 4: 对完整分支运行设计门禁**

取执行开始时记录的 base（ledger 中的基线；若未前进可用 `git merge-base origin/main HEAD`）。先提交当前文档后运行：

Run: `python3 scripts/checks/run_all.py --repo-root . --base "$BASE_SHA" --head HEAD`
Expected: 退出 0，stdout 含 `OK: 5 checks passed`，无违规；若失败，按输出定位修复、重跑测试并新增提交，不得修改规则/放宽测试来绕过。

- [ ] **Step 5: 工作区与记录检查**

Run: `git status --short --branch`
Expected: 分支工作区干净；没有密钥、`.local-context/`、未跟踪的测试临时文件或产品代码混入。若存在执行 ledger 等工作区记录，按 executing-plans 规则保留在仓库外或忽略，不提交。

---

## 规格覆盖对照

| 10 的要求 | 任务 |
| --- | --- |
| `check_links.py`、`check_diagrams.py` | 1、2 |
| `check_boundaries.py` 基础规则（对应 T-STATIC-01/02/04） | 3；依赖规则已按 01/02 修正 10 |
| 追溯表格式/初始 CSV/`check_traceability.py` | 4 |
| `check_docs_sync.py`（git 范围、PR 正文/文件、豁免正则、删除语义） | 5 |
| `run_all.py` 顺序/汇总/退出码 | 6 |
| `.github/workflows/design-guards.yml`（PR/push、测试、安全传 PR 正文） | 7 |
| 当前状态与入口文档同步、全量验证 | 8 |

**明确不在本计划内**：`T-STATIC-03`（registry 唯一来源）、`T-STATIC-05` 秘密扫描、`T-STATIC-06` 构建配置、`T-STATIC-07` schema 校验，固件构建/契约/单元/集成/资源测试，以及任何产品代码；这些必须由后续 `writing-plans` 计划实现并更新追溯状态。
