"""Move only the selected recovered site art to the Outpost mount."""

import json
from pathlib import Path
import unreal as ue

library = ue.EditorAssetLibrary
registry = ue.AssetRegistryHelpers.get_asset_registry()
tools = ue.AssetToolsHelpers.get_asset_tools()
project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
owner = project / "Mods/FactoryOutpost"
work = owner / "Developer/Recovered"
records = json.loads((work / "source-map.json").read_text(encoding="utf-8"))
registry.scan_paths_synchronous(["/FactoryParts/Works", "/FactoryOutpost"], True)

moves = []
for row in records:
    name = row["name"]
    destination = f"/FactoryOutpost/Works/{name}"
    if library.does_asset_exist(destination):
        continue
    asset = library.load_asset(row["target_object"])
    if asset is None:
        raise RuntimeError(f"Cannot read the recovered source: {name}")
    moves.append(ue.AssetRenameData(asset, "/FactoryOutpost/Works", name))
if moves and not tools.rename_assets(moves):
    raise RuntimeError("Could not move the site artwork")
ue.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
for row in records:
    source = f"/FactoryParts/Works/{row['name']}"
    redirect = project / f"Mods/FactoryParts/Content/Works/{row['name']}.uasset"
    if redirect.exists():
        data = library.find_asset_data(source)
        if str(data.asset_class_path.asset_name) != "ObjectRedirector":
            raise RuntimeError(f"Unmoved package: {source}")
        redirect.unlink()

for name in ("Outpost", "Rift"):
    task = ue.AssetImportTask()
    task.set_editor_property("filename", str(work / f"{name}.png"))
    task.set_editor_property("destination_path", "/FactoryOutpost/Icons")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    texture = library.load_asset(f"/FactoryOutpost/Icons/{name}")
    if texture is None:
        raise RuntimeError(f"Missing imported icon: {name}")
    texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("never_stream", True)
    if not library.save_loaded_asset(texture, only_if_is_dirty=False):
        raise RuntimeError(f"Icon did not save: {name}")

registry.scan_paths_synchronous(["/FactoryOutpost"], True)
options = ue.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                            include_hard_package_references=True)
references = {}
for entry in registry.get_assets_by_path("/FactoryOutpost", recursive=True):
    package = str(entry.package_name)
    dependencies = sorted(str(dep) for dep in registry.get_dependencies(package, options) or [])
    for dep in dependencies:
        if not dep.startswith(("/Script/", "/Game/", "/Engine/", "/FactoryParts/", "/FactoryOutpost/")):
            raise RuntimeError(f"Unowned dependency: {package} → {dep}")
        if dep.startswith(("/FactoryParts/", "/FactoryOutpost/")) and not library.does_asset_exist(dep):
            raise RuntimeError(f"Missing dependency: {package} → {dep}")
    references[package] = dependencies
(owner / "Developer/editor-references.json").write_text(json.dumps(references, indent=2), encoding="utf-8")
ue.log("Factory Outpost recovered artwork authored")
