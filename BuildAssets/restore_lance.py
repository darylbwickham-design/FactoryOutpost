"""Assemble the original rig from its tracked GitHub-sized chunks."""
from pathlib import Path
import hashlib
root=Path(__file__).resolve().parents[1]
parts=Path(__file__).resolve().parent/"LanceParts"
dest=root/"Content/Lance.bin"
expected=(parts/"sha256.txt").read_text().strip()
def sha(f):
    with f.open("rb") as stream:
        return hashlib.file_digest(stream,"sha256").hexdigest()
if dest.exists():
    if sha(dest)!=expected:
        raise ValueError("Existing Lance.bin differs; refusing to overwrite")
    print("Lance.bin already verified")
else:
    dest.parent.mkdir(parents=True,exist_ok=True)
    pending=dest.with_suffix(".bin.partial")
    with pending.open("xb") as out:
        for part in sorted(parts.glob("Lance.[0-9][0-9]")):
            with part.open("rb") as inp:
                while (chunk:=inp.read(1024*1024)):
                    out.write(chunk)
    if sha(pending)!=expected:
        raise ValueError("Reassembled file failed SHA-256")
    pending.rename(dest)
    print("Verified Lance.bin")
