"""Extract the published rig into this project's private staging directory."""
from pathlib import Path
from zipfile import ZipFile
import hashlib
import subprocess

ROOT = Path(__file__).resolve().parents[3]
EXPECTED = "fa4fb468eabf1bacdf69ba072d50e7241382ab8fbaf0316360123deac07a210c"

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(2097152), b""):
            h.update(chunk)
    return h.hexdigest()

def main():
    staging = ROOT / "tmp/RigCheck"
    rig = staging / "Extracted/Lance.bin"
    if rig.is_file() and digest(rig) == EXPECTED:
        print("Verified staged release rig")
        return
    staging.mkdir(parents=True, exist_ok=True)
    release = ROOT.parent / "output/Overtime-Dev/SMM-8.2.1/Ficsit/Highwater.zip"
    with ZipFile(release) as archive:
        (staging / "Lance.pak").write_bytes(archive.read(
            "Windows/Content/Paks/Windows/HighwaterLanceFactoryGame-Windows.pak"))
    subprocess.run(["D:/UECSS87/Engine/Binaries/Win64/UnrealPak.exe",
                    str(staging / "Lance.pak"), "-Extract", str(rig.parent)], check=True)
    if digest(rig) != EXPECTED:
        raise SystemExit("Published rig differs from the verified handoff")
    print("Verified extracted release rig", rig)

if __name__ == "__main__":
    main()
