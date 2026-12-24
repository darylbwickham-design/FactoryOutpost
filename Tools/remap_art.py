"""Run in the isolated OutpostArt editor project with PythonScript commandlet."""
import json
from pathlib import Path
import unreal

project = Path(unreal.Paths.project_dir())
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(
    ["/Highwater", "/FactoryOutpost"], True)
names = json.loads((project / "assets.json").read_text())
library = unreal.EditorAssetLibrary
assets = []
for name in names:
    old = "/Highwater/Works/" + name
    new = "/FactoryOutpost/Works/" + name
    asset = library.load_asset(new if library.does_asset_exist(new) else old)
    if not asset:
        raise RuntimeError("Cannot load " + name)
    assets.append((name, asset))
tools = unreal.AssetToolsHelpers.get_asset_tools()
moves = [unreal.AssetRenameData(asset, "/FactoryOutpost/Works", name)
         for name, asset in assets if asset.get_path_name().startswith("/Highwater/")]
if moves and not tools.rename_assets(moves):
    raise RuntimeError("Asset rename failed")
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous(["/FactoryOutpost"], True)
result = {}
for name, asset in assets:
    entry = {"path": asset.get_path_name()}
    data = library.find_asset_data("/FactoryOutpost/Works/" + name)
    if not data.is_valid():
        raise RuntimeError("Missing migrated asset registry entry " + name)
    options = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=True, include_hard_package_references=True,
        include_searchable_names=False, include_soft_management_references=False,
        include_hard_management_references=False)
    entry["dependencies"] = [str(x) for x in (registry.get_dependencies(data.package_name, options) or [])]
    if any(x.startswith("/Highwater/") for x in entry["dependencies"]):
        raise RuntimeError("Unmigrated dependency " + name)
    if isinstance(asset, unreal.StaticMesh):
        bounds = asset.get_bounding_box()
        entry["min"] = [bounds.min.x, bounds.min.y, bounds.min.z]
        entry["max"] = [bounds.max.x, bounds.max.y, bounds.max.z]
    result[name] = entry
(project / "remap-result.json").write_text(json.dumps(result, indent=2))
unreal.log("Factory Outpost art migration complete")
