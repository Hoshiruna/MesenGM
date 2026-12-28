"""Check PC-98 project, snapshot and frontend metadata without building."""

from collections import Counter, defaultdict
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as xml

PC98 = Path(__file__).resolve().parent
ROOT = PC98.parents[1]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_unique(values, label):
    repeats = sorted(key for key, count in Counter(values).items() if count > 1)
    require(not repeats, f"Duplicate {label} {repeats}")


def project_items(path, prefix, filters):
    tree = xml.parse(path)
    for node in tree.iter():
        node.tag = node.tag.split("}")[-1]

    groups = {node.get("Include") for node in tree.iter("Filter") if node.get("Include")}
    objects = defaultdict(list)
    entries = {}
    for node in tree.iter():
        name = node.get("Include", "").replace("\\", "/")
        if not name or node.tag not in ("ClCompile", "ClInclude", "None"):
            continue
        if node.tag == "ClCompile" and not filters:
            pattern = node.findtext("ObjectFileName", "$(IntDir)%(Filename).obj")
            obj = pattern.replace("%(Filename)", Path(name).stem)
            objects[obj.casefold()].append(name)
        if not name.startswith(prefix):
            continue
        require(name not in entries, f"Repeated {name} in {path.name}")
        if filters:
            require(node.findtext("Filter") in groups, f"Missing filter for {name}")
        entries[name] = node.tag

    for names in objects.values():
        if any(name.startswith(prefix) for name in names):
            require(len(names) == 1, f"Object name collision in {path.name} {names}")
    return entries


def check_project(project, folder):
    base = ROOT / project
    path = base / (project + ".vcxproj")
    prefix = folder + "/"
    entries = project_items(path, prefix, False)
    filters = project_items(path.with_suffix(".vcxproj.filters"), prefix, True)
    require(entries == filters, f"{project} project and filter entries differ")

    # Ignore compiler output and local editor files when checking source coverage.
    extensions = {".c", ".cpp", ".h", ".hpp", ".inc", ".tbl"}
    for name in entries:
        require((base / name).is_file(), f"Missing file {name}")
    for file in (base / folder).rglob("*"):
        if not file.is_file() or file.suffix.lower() not in extensions:
            continue
        name = file.relative_to(base).as_posix()
        require(name in entries, f"Missing project entry for {name}")
        if file.suffix in {".c", ".cpp"}:
            require(entries[name] == "ClCompile", f"Source excluded from compilation {name}")
    print(f"{project} contains {len(entries)} matching project and filter entries")


def check_snapshots():
    sections = (PC98 / "System/Pc98Sections.inc").read_text(encoding="utf-8")
    names = re.findall(r'^\s*\{\s*"([^"]+)"', sections, re.MULTILINE)
    require(names[:2] == ["PCCORE", "CPU286"] and names[-1] == "TERMINATE",
            "Unexpected state header or terminator")
    # NP2FENT stores only the first ten bytes of a section name.
    check_unique([name.encode("ascii")[:10] for name in names], "snapshot key")

    tables = (PC98 / "Hardware/statsave.tbl").read_text(encoding="utf-8")
    for table in ("evtproc", "evtnum", "dmaproc"):
        match = re.search(r"\b" + table + r"\[\]\s*=\s*\{(.*?)\};", tables, re.DOTALL)
        require(match, f"Missing snapshot table {table}")
        rows = re.findall(r"PROCID\(([^)]+)\),\s*(\w+)", match[1])
        require(rows and len(rows) == match[1].count("PROCID"), f"Unrecognized entry in {table}")
        keys = ["".join(re.findall(r"'(.)'", key)) for key, _ in rows]
        require(all(len(key) == 4 for key in keys), f"Invalid four-byte ID in {table}")
        check_unique(keys, f"{table} ID")
        check_unique([value for _, value in rows], f"{table} value")
    print(f"Checked {len(names)} section names and the event and DMA tables")


def check_frontend():
    # Both sides pass the configuration by value. Field order matters even if
    # adding or reordering fields happens to leave the total size unchanged.
    native = (ROOT / "Core/Shared/SettingTypes.h").read_text(encoding="utf-8")
    managed = (ROOT / "UI/Config/Pc98Config.cs").read_text(encoding="utf-8")
    config = re.search(r"struct Pc98Config\s*\{(.*?)\n\};", native, re.DOTALL)
    interop = re.search(r"struct InteropPc98Config\s*\{(.*?)\n\}", managed, re.DOTALL)
    require(config and interop, "Missing PC-98 interop configuration")
    fields = re.findall(r"uint32_t\s+(\w+)", config[1])
    buttons = re.findall(r"uint16_t\s+JoyKeys\[(\d+)\]", config[1])
    require(buttons == ["6"], "Expected six PC-98 joystick bindings")
    expected = [(32, name) for name in fields]
    expected.extend((16, name) for name in ("Up", "Down", "Left", "Right", "A", "B"))
    actual = [(int(width), name.strip())
              for width, names in re.findall(r"public UInt(16|32)\s+([^;]+);", interop[1])
              for name in names.split(",")]
    require(actual == expected, "PC-98 interop fields differ from the native layout")

    view = ROOT / "UI/Views/Pc98ConfigView.axaml"
    xml.parse(view)
    labels = set(re.findall(r"\{l:Translate (\w+)\}", view.read_text(encoding="utf-8")))
    labels.update(("insert", "eject", "readOnly", "direct", "separate", "empty", "unavailable"))
    for locale in ("en", "zh-cn"):
        resource = xml.parse(ROOT / "UI/Localization" / f"resources.{locale}.xml")
        forms = resource.findall(".//Form[@ID='Pc98ConfigView']")
        require(len(forms) == 1, f"Expected one PC-98 settings form in {locale}")
        ids = [item.get("ID") for item in forms[0].findall("Control")]
        check_unique(ids, f"PC-98 label in {locale}")
        missing = labels.difference(ids)
        require(not missing, f"Missing PC-98 labels in {locale} {sorted(missing)}")
    print(f"Checked {sum(width for width, _ in actual) // 8} configuration bytes and {len(labels)} frontend labels")


if __name__ == "__main__":
    try:
        check_project("Core", "Pc98")
        check_project("Utilities", "Math/SoftFloat")
        check_snapshots()
        check_frontend()
    except (ValueError, OSError, xml.ParseError) as error:
        sys.exit(str(error))
