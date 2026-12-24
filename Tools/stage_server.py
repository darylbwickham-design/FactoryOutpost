"""Create the isolated 588266 server runtime; never edit the source server installation."""
import json
import os
import shutil
from pathlib import Path

workspace = Path(__file__).resolve().parents[4]
source = workspace / "tmp/ppserver"
destination = workspace / "tmp/FOServer"
manifest = json.loads((source / "FactoryGame/Binaries/Win64/FactoryServer-Win64-Shipping.modules").read_text(encoding="utf-8-sig"))
assert manifest["BuildId"] == "588266", "Wrong server runtime"
assert destination.resolve().is_relative_to((workspace / "tmp").resolve())
immutable = {".pak", ".utoc", ".ucas", ".dll", ".exe", ".bin"}
count = 0
for root, directories, files in os.walk(source):
    relative = Path(root).relative_to(source)
    directories[:] = [d for d in directories if d.lower() not in {"saved", "userdata", "steamapps", ".git", "logs"}]
    if relative.as_posix().lower() == "factorygame/mods":
        directories[:] = [d for d in directories if d == "SML"]
    for name in files:
        path = Path(root) / name
        target = destination / relative / name
        if target.exists():
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        if path.suffix.lower() in immutable:
            os.link(path, target)
        else:
            shutil.copy2(path, target)
        count += 1
assert not (destination / "FactoryGame/Mods/Highwater").exists()
assert not (destination / "FactoryGame/Mods/PollutionProtocol").exists()
print(f"Private server staged: {destination}; {count} files; build 588266")
