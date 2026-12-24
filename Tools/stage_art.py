"""Make an isolated content-only project for remapping editable Outpost assets."""
from pathlib import Path
import json
import re
import shutil

PLUGIN = Path(__file__).resolve().parents[1]
ROOT = PLUGIN.parents[1]
PROJECT = ROOT / "tmp/OutpostArt"

def main():
    source = ROOT / "mods/OvertimeDev/Source/Highwater/Private"
    kinds = {"Jack", "Shoe", "Deck", "Console", "Bay", "Toe", "Pile", "Saddle", "Seal"}
    names = set()
    for file in ("RiftParts.inl", "RiftSkin.inl"):
        rows = re.findall(r'\{\d+, ERiftRig::(\w+), \d+, TEXT\("([^"]+)"\)', (source / file).read_text())
        names.update(name for kind, name in rows if kind in kinds)
    names.update(["M_Lance", "M_OutpostPaint", "M_OutpostTravel", "M_Rift10"])
    files = {}
    for path in (ROOT / "Inputs").rglob("*.uasset"):
        if path.stem in names and "RiftQC" not in path.parts:
            files.setdefault(path.stem, path)
    assert set(files) == names, names - files.keys()
    for name in ("Highwater", "FactoryOutpost"):
        folder = PROJECT / "Plugins" / name
        (folder / "Content/Works").mkdir(parents=True, exist_ok=True)
        (folder / (name + ".uplugin")).write_text(json.dumps({
            "FileVersion": 3, "Version": 1, "VersionName": "0.1.0",
            "FriendlyName": name, "CanContainContent": True
        }, indent=2))
    for name, path in files.items():
        target = PROJECT / "Plugins/Highwater/Content/Works" / path.name
        if not target.exists():
            shutil.copy2(path, target)
    (PROJECT / "OutpostArt.uproject").write_text(json.dumps({
        "FileVersion": 3,
        "Plugins": [{"Name": x, "Enabled": True} for x in
                    ["Highwater", "FactoryOutpost", "PythonScriptPlugin", "EditorScriptingUtilities", "GeometryScripting"]]
    }, indent=2))
    (PROJECT / "assets.json").write_text(json.dumps(sorted(names), indent=2))
    config = PROJECT / "Config"
    config.mkdir(exist_ok=True)
    (config / "DefaultGame.ini").write_text(
        '[/Script/Engine.AssetManagerSettings]\n'
        '+PrimaryAssetTypesToScan=(PrimaryAssetType="GameFeatureData",'
        'AssetBaseClass=/Script/GameFeatures.GameFeatureData,bHasBlueprintClasses=False,'
        'bIsEditorOnly=False,Directories=((Path="/Game")),SpecificAssets=,'
        'Rules=(Priority=0,ChunkId=-1,bApplyRecursively=True,CookRule=Unknown))\n'
        '[/Script/UnrealEd.ProjectPackagingSettings]\nbShareMaterialShaderCode=False\n')
    (config / "DefaultEngine.ini").write_text(
        '[/Script/WindowsTargetPlatform.WindowsTargetSettings]\n'
        'DefaultGraphicsRHI=DefaultGraphicsRHI_DX12\n'
        '!D3D11TargetedShaderFormats=ClearArray\n'
        '!D3D12TargetedShaderFormats=ClearArray\n'
        '+D3D12TargetedShaderFormats=PCD3D_SM6\n'
        '[/Script/Engine.RendererSettings]\nr.RayTracing=False\n')
    print("Art project", PROJECT, "assets", len(names))

if __name__ == "__main__":
    main()
