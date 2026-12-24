"""Stage a private source SDK. Never install or alter Highwater."""
import json
import shutil
import argparse
from pathlib import Path

WORKSPACE = Path(__file__).resolve().parents[4]
SOURCE = WORKSPACE / "tmp/FL3121"
DESTINATION = WORKSPACE / "tmp/FO"
PLUGIN = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--content", action="store_true", help="Copy editable SDK content for Blueprint authoring")
    args = parser.parse_args()
    assert DESTINATION.resolve().is_relative_to(WORKSPACE.resolve())
    descriptor = json.loads((SOURCE / "Mods/SML/SML.uplugin").read_text(encoding="utf-8-sig"))
    if descriptor["SemVersion"] != "3.12.1":
        raise SystemExit("Expected SML 3.12.1")
    excluded = {"Intermediate", "Content", ".git", "Saved", "Binaries"}
    count = 0
    for folder in ("Source", "Config", "Plugins", "Mods/SML"):
        for path in (SOURCE / folder).rglob("*"):
            relative = path.relative_to(SOURCE)
            if not path.is_file() or excluded.intersection(relative.parts):
                continue
            target = DESTINATION / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            if not target.exists():
                shutil.copy2(path, target)
            count += 1
    # Import libraries come from the matching SDK. All plugin code builds from source.
    for folder in ("Intermediate", "Plugins", "Mods/SML"):
        for path in (SOURCE / folder).rglob("*.lib"):
            if "Intermediate" not in path.parts:
                continue
            target = DESTINATION / path.relative_to(SOURCE)
            target.parent.mkdir(parents=True, exist_ok=True)
            if not target.exists():
                shutil.copy2(path, target)
    project = json.loads((SOURCE / "FactoryGame.uproject").read_text(encoding="utf-8-sig"))
    excluded_plugins = {"Highwater", "FactoryLive", "BroodHatcher", "FactoryDefence",
                        "TracktorLeaguePlus", "vehiclephysics"}
    project["Plugins"] = [p for p in project["Plugins"] if p["Name"] not in excluded_plugins]
    project["Plugins"].append({"Name": "FactoryOutpost", "Enabled": True})
    for name in ("PythonScriptPlugin", "EditorScriptingUtilities"):
        if not any(p["Name"] == name for p in project["Plugins"]):
            project["Plugins"].append({"Name": name, "Enabled": True})
    (DESTINATION / "FactoryGame.uproject").write_text(json.dumps(project, indent=2), encoding="utf8")
    target = DESTINATION / "Mods/FactoryOutpost"
    target.mkdir(parents=True, exist_ok=True)
    shutil.copy2(PLUGIN / "FactoryOutpost.uplugin", target)
    shutil.copytree(PLUGIN / "Source", target / "Source", dirs_exist_ok=True)
    if (PLUGIN / "Content").exists():
        shutil.copytree(PLUGIN / "Content", target / "Content", dirs_exist_ok=True)
    if args.content:
        shutil.copytree(SOURCE / "Content", DESTINATION / "Content", dirs_exist_ok=True)
        shutil.copytree(SOURCE / "Mods/SML/Content", DESTINATION / "Mods/SML/Content", dirs_exist_ok=True)
        for folder in (SOURCE / "Plugins").rglob("Content"):
            if folder.is_dir():
                shutil.copytree(folder, DESTINATION / folder.relative_to(SOURCE), dirs_exist_ok=True)
    print(f"SDK staged at {DESTINATION}, {count} dependency source files")

if __name__ == "__main__":
    main()
