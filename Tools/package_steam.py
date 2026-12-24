"""Package the staged Factory Outpost revision through the shared Steam builder."""

from pathlib import Path
import subprocess
import sys

tool = Path(__file__).resolve().parents[2] / "Tools/steam_build.py"
if len(sys.argv) != 1:
    raise SystemExit("Use steam_profile.py with exact archives to create a fresh private profile.")
subprocess.run([sys.executable, "-B", str(tool), "FactoryOutpost", "package"], check=True)
