"""Read private SDK Blueprints without changing or saving the native assets."""
import json
from pathlib import Path
import unreal

report = {}
subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
library = unreal.SubobjectDataBlueprintFunctionLibrary
for name, path in {
    "hub": "/Game/FactoryGame/Buildable/Factory/TradingPost/Build_TradingPost",
    "elevator": "/Game/FactoryGame/Buildable/Factory/SpaceElevator/Build_SpaceElevator",
}.items():
    blueprint = unreal.load_asset(path)
    if not blueprint:
        raise RuntimeError("Missing native Blueprint " + path)
    default = unreal.get_default_object(blueprint.generated_class())
    entry = {"class": default.get_class().get_path_name(), "components": []}
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        obj = library.get_object(data)
        if not obj:
            continue
        component = {"name": obj.get_name(), "class": obj.get_class().get_path_name()}
        if isinstance(obj, unreal.SceneComponent):
            component["location"] = str(obj.get_editor_property("relative_location"))
            component["rotation"] = str(obj.get_editor_property("relative_rotation"))
        if isinstance(obj, unreal.StaticMeshComponent):
            mesh = obj.get_editor_property("static_mesh")
            component["mesh"] = mesh.get_path_name() if mesh else None
        if isinstance(obj, unreal.SkeletalMeshComponent):
            mesh = obj.get_editor_property("skeletal_mesh_asset")
            component["mesh"] = mesh.get_path_name() if mesh else None
            # SDK mesh stubs can omit geometry. Retain that limitation in evidence.
            if mesh:
                component["bones"] = [str(obj.get_bone_name(i)) for i in range(obj.get_num_bones())]
        entry["components"].append(component)
    report[name] = entry

output = Path(unreal.Paths.project_dir()) / "Saved/FactoryOutpost/native-editor.json"
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(json.dumps(report, indent=2), encoding="utf8")
unreal.log("Factory Outpost native asset inventory: " + str(output))
