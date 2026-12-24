"""Author the additional static fittings under /FactoryOutpost, using the original paint palette.

Run in the private OutpostArt editor project. Dimensions are centimetres. These assets add
access and supports; the verified original deck and Lance geometry are never edited.
"""
import json
import math
from pathlib import Path
import unreal as u

DEST = "/FactoryOutpost/Models"
assets = u.EditorAssetLibrary
assets.make_directory(DEST)
material = u.load_asset("/FactoryOutpost/Works/M_OutpostPaint")
assert material
editor = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
COLORS = {name: i for i, name in enumerate([
    "gun", "iron", "black", "white", "trim", "orange", "gold", "copper",
    "nickel", "glass", "lens", "silver", "ice", "signal", "abyss", "concrete"])}

class Mesh:
    def __init__(self):
        self.vertices, self.triangles, self.normals, self.uv = [], [], [], []

    def quad(self, points, color):
        a, b, c = points[:3]
        ab = [b[i]-a[i] for i in range(3)]
        ac = [c[i]-a[i] for i in range(3)]
        # Unreal's front-facing triangles use the opposite winding to a right-handed cross.
        normal = [-(ab[1]*ac[2]-ab[2]*ac[1]), -(ab[2]*ac[0]-ab[0]*ac[2]), -(ab[0]*ac[1]-ab[1]*ac[0])]
        length = math.sqrt(sum(x*x for x in normal))
        if length < 1e-6:
            return
        first = len(self.vertices)
        self.vertices.extend(points)
        self.normals.extend([[x/length for x in normal]]*4)
        tile=(COLORS[color]+.5)/16.
        self.uv.extend([[tile-.02,.2],[tile+.02,.2],[tile+.02,.8],[tile-.02,.8]])
        self.triangles.extend([[first, first+1, first+2], [first, first+2, first+3]])

    def box(self, centre, half, color="gun", yaw=0):
        x,y,z = half
        points = [(-x,y,z),(x,y,z),(x,-y,z),(-x,-y,z),
                  (-x,y,-z),(x,y,-z),(x,-y,-z),(-x,-y,-z)]
        angle = math.radians(yaw)
        cs,sn = math.cos(angle),math.sin(angle)
        points = [[centre[0]+cs*a-sn*b, centre[1]+sn*a+cs*b, centre[2]+c] for a,b,c in points]
        for indices in ((0,1,2,3),(4,0,3,7),(5,1,0,4),(6,2,1,5),(7,3,2,6),(7,6,5,4)):
            self.quad([points[i] for i in indices], color)

    def beam(self, a, b, width=24, depth=35, color="iron"):
        centre = [(a[i]+b[i])*.5 for i in range(3)]
        run = math.hypot(b[0]-a[0], b[1]-a[1])
        self.box(centre, (run*.5,width*.5,depth*.5), color,
                 math.degrees(math.atan2(b[1]-a[1],b[0]-a[0])))

    def ring(self, inner, outer, low, high, color="gun", segments=64):
        for i in range(segments):
            a,b = 2*math.pi*i/segments,2*math.pi*(i+1)/segments
            def p(r,t,z): return [r*math.cos(t),r*math.sin(t),z]
            self.quad([p(inner,a,high),p(inner,b,high),p(outer,b,high),p(outer,a,high)], color)
            self.quad([p(inner,a,low),p(outer,a,low),p(outer,b,low),p(inner,b,low)], color)
            self.quad([p(outer,a,low),p(outer,a,high),p(outer,b,high),p(outer,b,low)], color)
            self.quad([p(inner,a,low),p(inner,b,low),p(inner,b,high),p(inner,a,high)], color)

    def finish(self, name):
        buffers = u.GeometryScriptSimpleMeshBuffers()
        buffers.vertices = [u.Vector(*p) for p in self.vertices]
        buffers.triangles = [u.IntVector(*p) for p in self.triangles]
        buffers.normals = [u.Vector(*p) for p in self.normals]
        buffers.uv0 = [u.Vector2D(*p) for p in self.uv]
        dynamic = u.DynamicMesh()
        u.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic, buffers)
        path = DEST + "/" + name
        if assets.does_asset_exist(path):
            mesh = assets.load_asset(path)
            u.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic, mesh, u.GeometryScriptCopyMeshToAssetOptions(), u.GeometryScriptMeshWriteLOD())
        else:
            options = u.GeometryScriptCreateNewStaticMeshAssetOptions()
            options.enable_collision = True
            options.enable_recompute_tangents = True
            mesh = u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic, path, options)[0]
        assert mesh
        mesh.set_material(0, material)
        if not mesh.get_editor_property("body_setup"):
            editor.add_simple_collisions(mesh,u.ScriptingCollisionShapeType.BOX)
        body = mesh.get_editor_property("body_setup")
        body.set_editor_property("collision_trace_flag",u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        body.set_editor_property("double_sided_geometry",True)
        assert assets.save_loaded_asset(mesh,False)
        bounds=mesh.get_bounding_box()
        return {"triangles":len(self.triangles),"vertices":len(self.vertices),
                "min":[bounds.min.x,bounds.min.y,bounds.min.z],
                "max":[bounds.max.x,bounds.max.y,bounds.max.z]}

def author_locker():
    # The stock locker actor supplies a hidden interaction box and character preview.
    # The positive-Y doors cover that box without changing the customization camera.
    locker = Mesh()
    locker.box((7.5,-35,75),(113,37,117),"iron")
    locker.box((7.5,-8,75),(109,18,113),"black")
    for x in (-47,62):
        locker.box((x,10,77),(52,4,108),"gun")
        locker.box((x,14,172),(48,1,9),"gold")
        locker.box((x,15,140),(23,2,12),"white")
        for z in (-12,0,12):
            locker.box((x,15,z),(26,2,2),"nickel")
        locker.box((x+34,18,83),(3,5,18),"orange")
    return locker.finish("SM_OutpostLocker")

if __name__ == "__main__":
    result = {}
    floor = Mesh()
    floor.box((0,0,-24),(450,340,24),"iron")
    for x in range(-360,361,180):
        for y in (-255,-85,85,255):
            floor.box((x,y,-2),(88,83,2),"gun")
    for y in (-330,330):
        floor.box((0,y,1),(442,3,1),"gold")
    for x in (-440,440):
        floor.box((x,0,1),(3,330,1),"gold")
    for x in (-400,-200,0,200,400):
        floor.box((x,0,-51),(12,330,27),"black")
    result["SM_AnnexFloor"] = floor.finish("SM_AnnexFloor")

    wall = Mesh()
    for x in (-430,430):
        wall.box((x,0,150),(18,18,150),"iron")
        wall.box((x,-21,150),(5,3,139),"orange")
    for z in (24,150,290): wall.box((0,0,z),(430,14,10),"iron")
    for x in (-320,-105,105,320):
        wall.box((x,5,144),(98,8,122),"black")
        wall.box((x,-6,210),(91,3,49),"white")
        for z in (75,91,107,123): wall.box((x,-7,z),(85,2,2),"nickel")
    result["SM_AnnexWall"] = wall.finish("SM_AnnexWall")

    roof = Mesh()
    roof.box((0,0,0),(455,345,18),"gun")
    for y in (-337,337): roof.box((0,y,23),(455,8,5),"orange")
    for x in (-440,440): roof.box((x,0,23),(8,337,5),"orange")
    for x in range(-360,361,90): roof.box((x,0,20),(3,325,2),"iron")
    result["SM_AnnexRoof"] = roof.finish("SM_AnnexRoof")

    post = Mesh()
    post.box((0,0,50),(10,10,50),"iron")
    for z in (3,97): post.box((0,0,z),(19,19,3),"black")
    post.box((-11,0,50),(1,3,43),"orange")
    result["SM_SupportPost"] = post.finish("SM_SupportPost")

    housing = Mesh()
    for y in (-130,130):
        housing.box((165,y,0),(165,10,100),"iron")
        housing.box((4,y,0),(4,14,106),"white")
    for z in (-110,110):
        housing.box((165,0,z),(165,140,10),"gun")
        housing.box((4,0,z),(4,140,14),"white")
        housing.box((-1,0,z),(2,115,3),"gold")
    housing.box((327,0,0),(3,120,100),"black")
    for y in range(-100,101,25): housing.box((320,y,0),(4,3,90),"iron")
    for y in (-125,125):
        for z in (-100,100): housing.box((-6,y,z),(3,5,5),"silver")
    result["SM_InputHousing"] = housing.finish("SM_InputHousing")

    bank = Mesh()
    for y in (-520,520): bank.box((0,y,-18),(200,20,18),"iron")
    for x in (-180,180): bank.box((x,0,-40),(20,540,22),"iron")
    for y in range(-500,501,100): bank.box((0,y,-5),(180,47,5),"gun")
    result["SM_InputBank"] = bank.finish("SM_InputBank")

    base = Mesh()
    base.ring(550,1500,-70,0,"gun")
    base.ring(550,570,0,8,"orange")
    base.ring(1460,1500,0,8,"gold")
    for angle in (40,-40,80,-80):
        cs,sn=math.cos(math.radians(angle)),math.sin(math.radians(angle))
        base.beam((cs*1400,sn*1400,-65),(cs*3900,sn*3900,-65),160,90,"iron")
        base.beam((cs*1550,sn*1550,-15),(cs*3740,sn*3740,-15),100,10,"gun")
        base.box((cs*3900,sn*3900,-55),(220,180,55),"black",angle)
    base.box((-2390,0,-20),(1060,240,20),"iron")
    base.box((-2390,0,-2),(1050,230,2),"gun")
    base.box((-3300,-410,-20),(310,410,20),"iron")
    for x in range(-3390,-1449,160):
        for y in (-230,230):
            if y < 0 and x < -2900: continue  # Open the route into the native console alcove.
            base.box((x,y,56),(6,6,56),"nickel")
    base.box((-2430,230,108),(980,5,5),"nickel")
    base.box((-2150,-230,108),(700,5,5),"nickel")
    for step in range(13):
        x=-3460-step*25
        top=-190*(step+1)/13
        base.box((x,0,top-6),(14,190,6),"gun")
        base.box((x-10,0,top+1),(3,185,1),"gold")
    result["SM_RiftIndependentBase"] = base.finish("SM_RiftIndependentBase")

    output=Path(u.Paths.project_dir())/"model-result.json"
    output.write_text(json.dumps(result,indent=2),encoding="utf8")
    u.log("Factory Outpost support models built: "+str(len(result)))

