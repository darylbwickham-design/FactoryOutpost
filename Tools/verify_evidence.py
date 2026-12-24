"""Verify recorded integration evidence. This does not substitute for the open gameplay audit."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "Evidence"
results = []

def read(name):
    return json.loads((root / name).read_text(encoding="utf-8-sig"))

def record(case, evidence, observation, platform="Steam", role="local authority"):
    results.append(dict(case=case, game_build=588266, sml="3.12.1", platform=platform,
                        role=role, preset="Vanilla", status="pass", evidence=evidence,
                        observation=observation))

payment = read("native-payment-steam.json")["nativePartialPaymentTest"]
assert payment["passed"] and payment["offered"] == 20
assert payment["remainingBefore"] - payment["remainingAfter"] == 20
assert payment["inventoryBefore"] == payment["inventoryAfter"]
record("native manual-payment control", "native-payment-steam.json", "20 offered parts were debited and credited exactly once.")

hub = read("hub-upgrades-steam.json")
assert hub["hubUpgradeAndShipPassed"] and hub["integratedBenchCraftPassed"]
tutorials = [x for x in hub["hubUpgradeChecks"] if x["schematicTypeName"] == "EST_Tutorial"]
assert len(tutorials) == 6
assert [(x["levelBefore"], x["levelAfter"]) for x in tutorials] == [(i, i+1) for i in range(6)]
assert all(x["paid"] and x["purchased"] for x in tutorials)
assert hub["startTag"] == "Grass Fields"
record("HUB upgrades, crafting and ship", "hub-upgrades-steam.json", "Six native upgrades, an integrated craft, and a paid milestone ship departure/return passed. API-driven gameplay fixture.")

server = read("server-six-belts-windows.json")
assert server["netMode"] == 1 and not server["serverAutoPause"]
assert server["nativeBeltFlowPassed"] and server["sourceItems"] == 0
assert sum(x["remaining"] for x in server["bill"]) == 0
assert server["phase"].endswith("GP_Project_Assembly_Phase_0")
assert len(server["buildings"]) == 2
rift = next(x for x in server["buildings"] if "Build_Rift" in x["class"])
assert len(rift["ports"]) == 6 and all(x["connected"] for x in rift["ports"])
record("six-input dedicated delivery", "server-six-belts-windows.json", "All six sources emptied into the remaining bill without a local player; sending was not invoked.", "WindowsServer", "dedicated server, no player")

settings = read("settings-steam.json")["settingsFixture"]
assert all(settings.values())
record("feature overrides and restoration", "settings-steam.json", "Storage/manual/input off, rejected conflicting definitions, no disabled manual debit, and vanilla restoration passed.")
results[-1]["preset"] = "test overrides, then Vanilla"

ui = read("settings-ui-steam.json")
assert ui["settingsRemoteAvailable"] and ui["settingsWidgetCount"] == 1 and ui["settingsWidgetInViewport"]
assert ui["startTag"] == "DuneDesert"
record("settings screen", "settings-ui-steam.json; settings-ui-steam.png", "One server-connected screen rendered; button/controller and remote-admin interaction checks remain open.")
outpost = next(x for x in ui["buildings"] if "Build_Outpost" in x["class"])
assert outpost["centralFloorCollision"] and outpost["workshopDeckCollisionHits"] == 12
assert ui["placementChecks"][0]["canConstruct"]
record("Outpost ground hologram and deck", "settings-ui-steam.json", "Native ground validation accepted the Outpost; twelve pads and the central floor had collision. Rift floor validation failed at this location.")

before, after = read("save-motion-before-steam.json"), read("save-motion-after-steam.json")
assert set(before["siteIds"]) == set(after["siteIds"])
for key in ("buildingProfile", "progressionProfile", "phase", "bill"):
    assert before[key] == after[key]
assert all(x.get("terminalParentMatches", True) for x in after["buildings"])
assert any(0 < x["savedElapsed"] < 22 for x in after["visualStates"])
record("partial and mid-motion reload", "save-motion-before-steam.json; save-motion-after-steam.json", "Stable sites, resolved rules, terminal ownership and paid amounts survived reload; a movement's saved elapsed time was retained.")
results[-1]["preset"] = "test overrides"

open_cases = ["native Rift floor comparison", "Build Gun input/debit/refunds", "native GUI send and all five bills",
              "Project Assembly launch/credits/post-game", "power wiring and respawn", "capsule access, lifts and ship clearance",
              "all eight poses/effects/paint/outline", "connected-belt save and backpressure", "unsafe-toggle inventory/wire checks",
              "multiplayer terminals, late join and reconnect", "dedicated send after player departure", "tier/order editor and reachability",
              "Overtime campaign provider and third-party example", "clean packaged Steam/Epic install", "legacy conversion and remaining audit rows"]
report = dict(standalone_ready=False, full_handoff_complete=False, verified=results,
              open_cases=[dict(case=x, status="untested or in progress") for x in open_cases])
(root / "acceptance-status.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
print(json.dumps(dict(verified=len(results), open_cases=len(open_cases), standalone_ready=False)))
