"""Author the Outpost underbody and terminal outline in the private SDK."""
from pathlib import Path
import json
import math
import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())).parents[1]
TOOLS = ROOT / "OvertimeModular/Modules/FactoryOutpost/Tools"
exec((TOOLS / "build_models.py").read_text().split('if __name__')[0])

# A recessed steel belly follows the circle and six main angled arms. The
# per-wing pieces sit inside the deck edge. Terrain contact stays with the jacks.
belly = Mesh()
belly.ring(0.1, 1330.0, -185.0, -50.0, "iron", 64)
belly.ring(0.1, 1365.0, -59.0, -45.0, "gun", 64)
def rib(a0, a1, cross, width, yaw):
    a = math.radians(yaw)
    x = (a0 + a1) / 2
    centre = (x * math.cos(a) - cross * math.sin(a),
              x * math.sin(a) + cross * math.cos(a), -104)
    belly.box(centre, ((a1 - a0) / 2, width, 49), "gun", yaw)
for angle in (-120, 120):
    rib(1300, 3840, 0, 710, angle)
for angle in (-80, -40, 40, 80):
    rib(1300, 3940, 0, 220, angle)
rib(1290, 2360, 0, 710, 0)
for side in (-1, 1):
    rib(2390, 3210, side * 570, 220, 0)
rib(1260, 3200, 0, 170, 180)
for side in (-1, 1):
    rib(2400, 3490, side * 1005, 635, 180)
u.log("Outpost underbody " + str(belly.finish("SM_V22Underbody")))

# Extract the terminal surface from the original Outpost art. This mesh is
# rendered only as an outline proxy. Duplicate shared vertices are combined by ID.
deck = json.loads((ROOT / "OvertimeModular/Recovered-821/Raw/SM_R10_Deck_94fa5c5b1.json").read_text())
verts = deck["v"]
def terminal(index):
    x, y, z = verts[index]
    return 2093 <= x <= 2252 and -458 <= y <= -254 and 8 <= z <= 251
desk = Mesh()
index_map = {}
for triangle in deck["tri"]:
    if not all(map(terminal, triangle)):
        continue
    for index in triangle:
        if index not in index_map:
            index_map[index] = len(desk.vertices)
            desk.vertices.append(verts[index])
            desk.normals.append(deck["n"][index])
            desk.uv.append(deck["uv"][index])
    desk.triangles.append([index_map[index] for index in triangle])
assert len(desk.triangles) > 1000
u.log("Outpost terminal outline " + str(desk.finish("SM_V22HubTerminalOutline")))
u.log("Factory Outpost 0.11.2 models authored")
