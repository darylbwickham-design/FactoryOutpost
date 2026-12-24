"""Stage the recovered site art for the Outpost editor import."""

import csv
import hashlib
import json
from pathlib import Path
import shutil
import struct
import zlib

MODULAR = Path(__file__).resolve().parents[3]
READY = MODULAR / "Recovered-821/Ready"
SDK = MODULAR.parent / "tmp/SolSDK"
OWNER = SDK / "Mods/FactoryOutpost"


def hub_icon(target):
    # Flatten the recovered deck outline into a transparent, readable build-menu icon.
    mesh = json.loads((READY.parent / "Raw/SM_R10_Deck_94fa5c5b1.json").read_text())
    size = 128
    vertices = mesh["v"]
    xs = [point[0] for point in vertices]
    ys = [point[1] for point in vertices]
    left, top = min(xs), min(ys)
    scale = 112 / max(max(xs) - left, max(ys) - top)
    offset_x = (size - scale * (max(xs) - left)) / 2
    offset_y = (size - scale * (max(ys) - top)) / 2
    projected = [(round(offset_x + (x - left) * scale), round(offset_y + (y - top) * scale))
                 for x, y, _ in vertices]
    rows = [bytearray(size * 4) for _ in range(size)]
    for triangle in mesh["tri"]:
        corners = [projected[index] for index in triangle]
        if len(set(corners)) != 3:
            continue
        a, b, c = corners
        for y in range(min(a[1], b[1], c[1]), max(a[1], b[1], c[1])):
            scan = y + .5
            edges = [p[0] + (q[0] - p[0]) * (scan - p[1]) / (q[1] - p[1])
                     for p, q in ((a, b), (b, c), (c, a))
                     if min(p[1], q[1]) <= scan < max(p[1], q[1])]
            if len(edges) == 2:
                start, end = sorted(round(x) for x in edges)
                rows[y][start * 4:end * 4] = bytes((229, 169, 84, 255)) * (end - start)

    def chunk(label, data):
        return struct.pack(">I", len(data)) + label + data + struct.pack(">I", zlib.crc32(label + data))

    target.write_bytes(b"\x89PNG\r\n\x1a\n"
                       + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
                       + chunk(b"IDAT", zlib.compress(b"".join(b"\x00" + row for row in rows)))
                       + chunk(b"IEND", b""))


def main():
    if not (OWNER / "FactoryOutpost.uplugin").is_file():
        raise FileNotFoundError(OWNER)
    prepared = OWNER / "Developer/Recovered"
    prepared.mkdir(parents=True, exist_ok=False)
    with (READY / "catalogue.csv").open(encoding="utf-8-sig", newline="") as stream:
        records = [row for row in csv.DictReader(stream) if row["staging_note"] == "existing_outpost_overlap"]
    original = OWNER / "Content/Works"
    backup = prepared / "prior-works"
    backup.mkdir()
    if {file.stem for file in original.glob("*.uasset")} != {row["name"] for row in records}:
        raise ValueError("Recovered site asset identities differ from the private Outpost sources")
    for record in records:
        name = record["name"] + ".uasset"
        source = READY / "Mods/FactoryParts/Content/Works" / name
        if hashlib.sha256(source.read_bytes()).hexdigest() != record["sha256"]:
            raise ValueError(f"Recovered source changed: {source}")
        import_path = SDK / "Mods/FactoryParts/Content/Works" / name
        if import_path.exists():
            raise FileExistsError(import_path)
        shutil.copyfile(source, import_path)
        (original / name).rename(backup / name)
    hub_icon(prepared / "Outpost.png")
    shutil.copyfile(READY.parent / "Loose/Resources/Rift/Column1.png", prepared / "Rift.png")
    (prepared / "source-map.json").write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
