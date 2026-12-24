"""Compare two disposable native probe captures; fail on changed paid quantities or site identity."""
import argparse
import json
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("before", type=Path)
parser.add_argument("after", type=Path)
args = parser.parse_args()
before = json.loads(args.before.read_text(encoding="utf-8-sig"))
after = json.loads(args.after.read_text(encoding="utf-8-sig"))
assert set(before["siteIds"]) == set(after["siteIds"]), "Site identity changed"
for key in ("buildingProfile", "progressionProfile", "phase", "target", "completed", "bill"):
    assert before[key] == after[key], f"Saved {key} changed"
assert after["hubBuilt"] and after["elevatorBuilt"]
old_buildings = {x["class"]: x for x in before["buildings"]}
new_buildings = {x["class"]: x for x in after["buildings"]}
assert old_buildings.keys() == new_buildings.keys()
for cls, building in new_buildings.items():
    previous = old_buildings[cls]
    assert building["outpostModelReady"]
    if "terminalParentMatches" in building:
        assert building["terminalParentMatches"]
        assert building["generators"] == previous["generators"] == 2
        assert building["workshopDeckCollisionHits"] == 12
        services = {x["kind"]: x for x in building["services"]}
        assert services["storage"]["hidden"], "Disabled storage reappeared"
    ports = {x["name"]: x for x in building["ports"]}
    old_ports = {x["name"]: x for x in previous["ports"]}
    assert ports.keys() == old_ports.keys()
    for name, port in ports.items():
        for key in ("registered", "connected", "localLocation", "normal"):
            assert port[key] == old_ports[name][key], f"{name}: {key} changed"
print(json.dumps({"passed": True, "sites": len(after["siteIds"]),
                  "buildingProfile": after["buildingProfile"], "bill": after["bill"]}))
