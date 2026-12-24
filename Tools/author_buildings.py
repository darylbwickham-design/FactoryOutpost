"""Author private derived native building assets. Never save a /Game asset."""
from pathlib import Path
import json
import unreal

DEST = "/FactoryOutpost/Buildings"
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous(["/FactoryOutpost", "/Game/FactoryGame/Buildable", "/Game/FactoryGame/Recipes"], True)

def derive(name, parent):
    path = DEST + "/" + name
    existing = unreal.load_asset(path) if assets.does_asset_exist(path) else None
    if existing:
        if not unreal.MathLibrary.class_is_child_of(existing.generated_class(), parent):
            raise RuntimeError("Conflicting authoring output " + path)
        return existing
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    result = tools.create_asset(name, DEST, unreal.Blueprint, factory)
    if not result:
        raise RuntimeError("Cannot create " + path)
    return result

def save(blueprint):
    if not blueprint.get_path_name().startswith("/FactoryOutpost/"):
        raise RuntimeError("Refusing to save a non-Outpost asset")
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    if not assets.save_loaded_asset(blueprint, False):
        raise RuntimeError("Cannot save " + blueprint.get_path_name())

result = {}
for name, recipe_path in {
    "Outpost": "/Game/FactoryGame/Recipes/Buildings/Recipe_TradingPost.Recipe_TradingPost_C",
    "Rift": "/Game/FactoryGame/Recipes/Buildings/TowTruck/Recipe_SpaceElevator.Recipe_SpaceElevator_C",
}.items():
    native_recipe = unreal.load_class(None, recipe_path)
    if not native_recipe:
        raise RuntimeError("Missing native recipe " + recipe_path)
    recipe_default = unreal.get_default_object(native_recipe)
    native_product = recipe_default.get_editor_property("mProduct")[0].item_class
    native_building = unreal.get_default_object(native_product).get_editor_property("mBuildableClass")
    building = derive("Build_" + name, native_building)
    handles = subobjects.k2_gather_subobject_data_for_blueprint(building)
    has_carrier = any(isinstance(unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
        unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)), unreal.OutpostCarrierComponent) for h in handles)
    if not has_carrier:
        _, reason = subobjects.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=handles[0], new_class=unreal.OutpostCarrierComponent,
            blueprint_context=building))
        if str(reason):
            raise RuntimeError("Cannot add carrier: " + str(reason))
    default = unreal.get_default_object(building.generated_class())
    if name == "Outpost":
        deck = unreal.load_asset("/FactoryOutpost/Works/SM_R10_Deck_94fa5c5b1")
        assert deck
        default.set_editor_property("mStages", [deck]*len(default.get_editor_property("mStages")))
        # These are native default subobjects owned by this derived CDO, never the parent.
        for field, location, yaw in (
            ("mWorkBenchLocation", (3671.464,540,-25.493),90),
            ("mStorageLocation", (3965,366.592,9.955),0),
            ("mCharacterCustomizationLocation", (3767.5,-742.630,83.514),0),
            ("mPioneerPottyLocation", (4237.482,-596.886,-20.533),0),
            ("mHubTerminalLocation", (2181,-356,398),0),
            ("mGenerator1Location", (3100,-580,200),90),
            ("mGenerator2Location", (3100,580,200),90),
        ):
            anchor = default.get_editor_property(field)
            if anchor.get_outer() != default:
                raise RuntimeError("Refusing to edit a parent-owned native component: "+field)
            anchor.set_editor_property("relative_location",unreal.Vector(*location))
            anchor.set_editor_property("relative_rotation",unreal.Rotator(0,yaw,0))
    # GetObjectForBlueprint creates an inherited component override in the child asset.
    # Only the derived assets receive the new main shell, including the build preview.
    main_name = "MainMesh_GEN_VARIABLE"
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(building):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj and obj.get_name() == main_name and isinstance(obj,unreal.StaticMeshComponent):
            override = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data,building)
            if not override or not override.get_path_name().startswith("/FactoryOutpost/"):
                raise RuntimeError("No private main mesh override for "+name)
            shell = unreal.load_asset("/FactoryOutpost/Works/SM_R10_Deck_94fa5c5b1" if name == "Outpost"
                                      else "/FactoryOutpost/Models/SM_RiftIndependentBase")
            assert shell
            override.set_static_mesh(shell)
            override.set_editor_property("relative_location",unreal.Vector(0,0,190))
            break
    else:
        raise RuntimeError("Missing inherited main mesh for "+name)
    if name == "Rift":
        centres=(-1550,-1150,-750,750,1150,1550)
        found=set()
        for handle in subobjects.k2_gather_subobject_data_for_blueprint(building):
            data=unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
            obj=unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
            if not obj: continue
            for index,y in enumerate(centres,1):
                if obj.get_name().lower() == f"input{index}_gen_variable":
                    override=unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data,building)
                    if not override or not override.get_path_name().startswith("/FactoryOutpost/"):
                        raise RuntimeError("No private conveyor component override")
                    override.set_editor_property("relative_location",unreal.Vector(-4200,y,290))
                    override.set_editor_property("relative_rotation",unreal.Rotator(0,180,0))
                    found.add(index)
        if found != set(range(1,7)):
            raise RuntimeError("Missing native conveyor components: "+str(found))
    default.set_editor_property("mClearanceData",unreal.OutpostLayoutLibrary.get_building_clearance(name=="Outpost",None))
    save(building)
    descriptor = derive("Desc_" + name, native_product)
    unreal.get_default_object(descriptor.generated_class()).set_editor_property("mBuildableClass", building.generated_class())
    save(descriptor)
    recipe = derive("Recipe_" + name, native_recipe)
    unreal.get_default_object(recipe.generated_class()).set_editor_property("mProduct", [
        unreal.ItemAmount(item_class=descriptor.generated_class(), amount=1)])
    save(recipe)
    result[name] = {
        "nativeRecipe": recipe_path,
        "nativeBuilding": native_building.get_path_name(),
        "building": building.generated_class().get_path_name(),
        "descriptor": descriptor.generated_class().get_path_name(),
        "recipe": recipe.generated_class().get_path_name(),
        "ingredients": str(recipe_default.get_editor_property("mIngredients")),
    }

output = Path(unreal.Paths.project_dir()) / "Saved/FactoryOutpost/authored-buildings.json"
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(json.dumps(result, indent=2), encoding="utf8")
unreal.log("Factory Outpost derived building authoring complete: " + str(output))
