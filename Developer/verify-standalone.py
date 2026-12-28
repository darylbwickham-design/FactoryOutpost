"""Cheap source gate. Run from any directory. Never starts Unreal or reads a save."""
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "Source/FactoryOutpost"


def check(condition, message):
    if not condition:
        raise SystemExit(message)


descriptor = json.loads((ROOT / "FactoryOutpost.uplugin").read_text(encoding="utf-8"))
plugins = {p["Name"] for p in descriptor["Plugins"] if p["Enabled"]}
check(plugins == {"SML", "ProceduralMeshComponent"}, f"Unexpected plugin set: {plugins}")
blocked = ("FactoryParts", "FactoryIndustry", "Highwater", "Overtime", "FactorySounds", "FactoryAnomalies")
build = (SRC / "FactoryOutpost.Build.cs").read_text(encoding="utf-8")
for name in blocked:
    check(name not in build, f"Build dependency on {name}")
sources = [p for p in SRC.rglob("*") if p.suffix in (".cpp", ".h", ".inl")]
for path in sources:
    code = path.read_text(encoding="utf-8")
    check(not re.search(r'#include\s*[<"](?:[^">]*/)?Factory(?:Capabilities|WorldPlan|Settings|ActorBinding)\.h', code), path)
    check(not re.search(r'\b(?:UFactoryWorldPlan|UFactorySettings|IFactoryMountHost|FFactory(?:Definition|PlanStamp|ActorBinding|Seat|CapabilityRequirement|MountRequest))\b', code), path)
    for name in blocked:
        check(f"/{name}/" not in code and f"/Script/{name}" not in code, path)
assets = list((ROOT / "Content").rglob("*.uasset"))
check(assets, "Missing editable assets")
for path in assets:
    data = path.read_bytes().lower()
    for name in blocked:
        for encoding in ("ascii", "utf-16-le"):
            check(name.lower().encode(encoding) not in data, f"Review {name} reference in {path.name}")
plan = (SRC / "Private/OutpostPlan.cpp").read_text(encoding="utf-8")
for token in ('IsStruct(TEXT("FactoryActorBinding"))', 'IsStruct(TEXT("FactoryPlanStamp"))',
              'ActorPath.ResolveObject()', 'GetWorld()->GetNetMode()!=NM_Client',
              'if (!KnowsCampaign(Selection))', 'if (!Failure.IsEmpty()) return nullptr;'):
    check(token in plan, f"Missing guard {token}")
check(plan.index('return Bridge()->Finish(') < plan.index('if (!ResolveLocal('), "Double activation risk")
types = (SRC / "Public/OutpostPlan.h").read_text(encoding="utf-8")
bridge = (ROOT / "Developer/PartsBridge/OutpostPartsAdapter.h").read_text(encoding="utf-8")
body = types.split("struct FACTORYOUTPOST_API FOutpostDefinition\n")[1].split("};")[0]
fields = re.findall(r'UPROPERTY\([^\n]*?\)\s+.*?\s+(\w+)\s*(?:=|;)', body)
check(len(fields) == 28, f"Check guide schema {fields}")
for field in fields:
    check("Src." + field in bridge and "Dst." + field in bridge, f"Adapter loses {field}")
for forbidden in ("RemoveFromInventory", "SubmitOrder", "GiveAccessToSchematic", "CompletedOrders"):
    check(forbidden not in plan + bridge, "Plan or adapter attempted a second payment path")
print(f"Standalone source checks passed for {len(sources)} source files, {len(assets)} assets and {len(fields)} bridge fields.")
print("This does not check a binary import table, cooked packages, save deserialization or gameplay.")
