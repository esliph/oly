#!/usr/bin/env python3
"""Reports the places where an engine plugin of plugins/ should be registered and is not.

Usage: python3 -I check_wiring.py [--root <repo>] [<plugin>...]
With no plugin it checks every folder of plugins/. Exits 0 with nothing missing, 1 printing "<plugin>: <file>: <problem>"
per problem, and 2 for a plugin with no folder.
"""

import argparse
import re
import sys
from pathlib import Path

ARCHITECTURE = "docs/explanation/architecture"
PLUGIN_CALL = re.compile(r"oly_add_engine_plugin\(([^)]*)\)")
PHASE_CALL = re.compile(r"addPhase<(?:\w+::)*(\w+)>")


def read(path):
    return path.read_text(encoding="utf-8") if path.is_file() else ""


def without_cmake_comments(text):
    return re.sub(r"#.*", "", text)


def cmake_arguments(call):
    arguments = {}
    keyword = None

    for token in call.split():
        if token in ("NAME", "SCHEMA", "DEPENDS", "PLUGINS"):
            keyword = token
            arguments[keyword] = []
        elif keyword:
            arguments[keyword].append(token)

    return arguments


def section(text, heading):
    match = re.search(rf"^{re.escape(heading)}\n(.*?)(?=^## |\Z)", text, re.MULTILINE | re.DOTALL)
    return match.group(1) if match else ""


def names_in(text):
    return set(re.findall(r"\w+", text))


def check_build(root, plugin, report):
    native = root / "plugins" / plugin / "native"
    cmake_path = f"plugins/{plugin}/native/CMakeLists.txt"
    cmake = without_cmake_comments(read(root / cmake_path))
    call = PLUGIN_CALL.search(cmake)
    arguments = cmake_arguments(call.group(1)) if call else {}

    if arguments.get("NAME") != [plugin]:
        report(cmake_path, f"no oly_add_engine_plugin(NAME {plugin} ...)")

    if f"add_subdirectory({plugin}/native)" not in without_cmake_comments(read(root / "plugins/CMakeLists.txt")):
        report("plugins/CMakeLists.txt", f"no add_subdirectory({plugin}/native): the plugin is never built")

    has_schema = (root / "plugins" / plugin / f"{plugin}.oly").is_file()

    if has_schema and "SCHEMA" not in arguments:
        report(cmake_path, f"{plugin}.oly exists, but the call has no SCHEMA")

    check_tests(native / "tests", f"plugins/{plugin}/native/tests", cmake, report)

    return arguments


def check_tests(directory, label, plugin_cmake, report):
    sources = sorted(directory.glob("*.cpp"))
    tests_cmake = without_cmake_comments(read(directory / "CMakeLists.txt"))

    if not sources:
        report(label, "no test")
        return

    if "add_subdirectory(tests)" not in plugin_cmake:
        report(label, "the plugin's CMakeLists.txt has no add_subdirectory(tests)")

    for source in sources:
        if not re.search(rf"(?<![\w/]){re.escape(source.name)}(?!\w)", tests_cmake):
            report(f"{label}/{source.name}", "not in tests/CMakeLists.txt: it is never compiled")

    for case in re.findall(r'^\s*\{"(\w+)",\s*\w+,', read(directory / "contract_death.cpp"), re.MULTILINE):
        if case not in names_in(tests_cmake):
            report(f"{label}/contract_death.cpp", f"case {case} is not in CASES: it never runs")


def check_docs(root, plugin, report):
    page = plugin.replace("_", "-") + ".md"
    plugins_page = f"{ARCHITECTURE}/plugins.md"
    architecture = read(root / plugins_page)

    if not (root / "docs/reference/plugins" / page).is_file():
        report(f"docs/reference/plugins/{page}", "no reference page")

    if f"]({page})" not in read(root / "docs/reference/plugins/README.md"):
        report("docs/reference/plugins/README.md", "no row")

    if f"](reference/plugins/{page})" not in read(root / "docs/README.md"):
        report("docs/README.md", "no row in the Plugins table")

    # essentials2d and essentials3d share the section "essentials".
    if f"\n## {plugin}\n" not in architecture and f"\n## {re.sub('[23]d$', '', plugin)}\n" not in architecture:
        report(plugins_page, f"no section '## {plugin}'")

    phase_rows = [row for row in section(architecture, "## Phases").splitlines() if row.startswith("|") and f"`{plugin}`" in row.split("|")[1]]

    for source in sorted((root / "plugins" / plugin / "native/src").glob("*.cpp")):
        for phase in PHASE_CALL.findall(read(source)):
            if not any(f"`{phase}`" in row for row in phase_rows):
                report(plugins_page, f"phase {phase} is not in the table of '## Phases'")

    diagram = read(root / ARCHITECTURE / "README.md")

    if not any(plugin in names_in(line) for line in diagram.splitlines() if line.startswith(" plugins (")):
        report(f"{ARCHITECTURE}/README.md", "not in the diagram")

    repository_map = read(root / "docs/reference/contributor/repository.md")

    if not any(plugin in names_in(line) for line in repository_map.splitlines() if line.startswith("plugins/")):
        report("docs/reference/contributor/repository.md", "not in the plugins/ line")

    if plugin not in names_in(read(root / "CHANGELOG.md")):
        report("CHANGELOG.md", "no entry")


def check_dependency_row(root, plugin, arguments, report):
    path = f"{ARCHITECTURE}/modules-and-boundaries.md"
    row = next((line for line in read(root / path).splitlines() if line.startswith(f"| `{plugin}` |")), None)

    if row is None:
        report(path, "no row in the table of plugins")
        return

    cells = row.split("|")

    for keyword, cell in (("DEPENDS", cells[3]), ("PLUGINS", cells[4])):
        declared = set(arguments.get(keyword, []))
        # Text after ';' in a cell says where the plugin is built.
        documented = names_in(cell.split(";")[0]) - {"none"}

        if declared != documented:
            report(path, f"{keyword} is '{' '.join(sorted(declared))}' in CMake and '{' '.join(sorted(documented))}' in the table")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=Path("."))
    parser.add_argument("plugins", nargs="*")
    options = parser.parse_args()

    existing = sorted(path.name for path in (options.root / "plugins").glob("*") if path.is_dir())
    unknown = [plugin for plugin in options.plugins if plugin not in existing]

    if unknown or not existing:
        print(f"no folder in plugins/ for: {' '.join(unknown) or 'any plugin (wrong --root?)'}", file=sys.stderr)
        return 2

    problems = []

    for plugin in options.plugins or existing:
        def report(path, problem, plugin=plugin):
            problems.append(f"{plugin}: {path}: {problem}")

        arguments = check_build(options.root, plugin, report)
        check_docs(options.root, plugin, report)
        check_dependency_row(options.root, plugin, arguments, report)

    for problem in problems:
        print(problem)

    if not problems:
        print("wired")

    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
