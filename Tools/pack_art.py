"""Package only migrated cooked assets and the verified rig for isolated testing."""
from pathlib import Path
import hashlib
import json
import subprocess
import argparse

PLUGIN = Path(__file__).resolve().parents[1]
ROOT = PLUGIN.parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", action="store_true", help="Package the full private SDK DLC cook")
    args = parser.parse_args()
    project = ROOT.parent / "tmp/FO" if args.sdk else ROOT / "tmp/OutpostArt"
    sandbox = project / ("Mods/FactoryOutpost/Saved/Cooked/Windows" if args.sdk else "Saved/Cooked/Windows")
    if args.sdk:
        candidates = list(sandbox.glob("**/FactoryOutpost/Content"))
        assert len(candidates) == 1, candidates
        cooked = candidates[0]
    else:
        cooked = sandbox / "OutpostArt/Plugins/FactoryOutpost/Content"
    rig = ROOT / "tmp/RigCheck/Extracted/Lance.bin"
    expected = json.loads((PLUGIN / "Evidence/art-dependencies.json").read_text())
    if args.sdk:
        expected.update({p.stem: {} for p in (PLUGIN / "Content").rglob("*.uasset")})
    assert {p.stem for p in cooked.rglob("*.uasset")} == set(expected), "Incomplete cook"
    assert rig.stat().st_size == 349011796
    output = ROOT / ("output/FactoryOutpost/Development" if args.sdk else "output/FactoryOutpost/Art")
    output.mkdir(parents=True, exist_ok=True)
    paths = sorted(p for p in cooked.rglob("*") if p.suffix in {".uasset", ".ubulk", ".uptnl"})
    entries = [(rig, "Lance.bin")]
    response = output / "art.rsp"
    response.write_text("".join(
        f'"{source}" "../../../FactoryGame/Mods/FactoryOutpost/Content/{relative}"\n'
        for source, relative in entries))
    package = output / "FactoryOutpostFactoryGame-Windows.pak"
    subprocess.run(["D:/UECSS87/Engine/Binaries/Win64/UnrealPak.exe", str(package),
                    "-create=" + str(response), "-compress",
                    "-compressionformats=Oodle", "-compressmethod=Kraken", "-compresslevel=4"], check=True)
    io_response = output / "io.rsp"
    io_response.write_text("".join(
        f'"{source}" "../../../FactoryGame/Mods/FactoryOutpost/Content/{source.relative_to(cooked).as_posix()}" -compress\n'
        for source in paths))
    commands = output / "io.commands"
    toc = output / "FactoryOutpostFactoryGame-Windows.utoc"
    commands.write_text(f'-Output="{toc}" -ContainerName=FactoryOutpostFactoryGame-Windows -ResponseFile="{io_response}"\n')
    metadata_candidates = list(sandbox.glob("**/Metadata/packagestore.manifest"))
    assert len(metadata_candidates) == 1, metadata_candidates
    metadata = metadata_candidates[0].parent
    project_file = project / ("FactoryGame.uproject" if args.sdk else "OutpostArt.uproject")
    plugin_file = project / ("Mods/FactoryOutpost/FactoryOutpost.uplugin" if args.sdk else "Plugins/FactoryOutpost/FactoryOutpost.uplugin")
    subprocess.run(["D:/UECSS87/Engine/Binaries/Win64/UnrealPak.exe", str(project_file),
                    "-CreateDLCContainer=" + str(plugin_file),
                    "-PackageStoreManifest=" + str(metadata / "packagestore.manifest"),
                    "-CookedDirectory=" + str(sandbox), "-ScriptObjects=" + str(metadata / "scriptobjects.bin"),
                    "-Commands=" + str(commands), "-compressionformats=Oodle", "-compressmethod=Kraken",
                    "-compresslevel=4", "-WriteBackMetadataToAssetRegistry=Disabled"], check=True)
    packages = [package, toc, toc.with_suffix(".ucas")]
    summary = {"assets": len(expected), "files": [
        {"name": p.name, "bytes": p.stat().st_size, "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
        for p in packages]}
    (PLUGIN / ("Evidence/development-package.json" if args.sdk else "Evidence/art-package.json")).write_text(json.dumps(summary, indent=2))
    print(json.dumps(summary))

if __name__ == "__main__":
    main()
