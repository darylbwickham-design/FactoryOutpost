import unreal as u,math
from pathlib import Path
path=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=path.parents[1]/'OvertimeModular/Modules/FactoryOutpost/Tools/build_models.py'
exec(src.read_text().split('if __name__')[0])
mesh=u.load_asset('/FactoryOutpost/Works/SM_R10_Deck_94fa5c5b1')
dyn=u.DynamicMesh()
u.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh,dyn,u.GeometryScriptCopyMeshFromAssetOptions(),u.GeometryScriptMeshReadLOD())
pos,gaps=u.GeometryScript_MeshQueries.get_all_vertex_positions(dyn,False)[-2:]
api=u.GeometryScript_List
vs=api.convert_vector_list_to_array(pos)
u.log('FIT vertices '+str(len(vs)))
n=0
for i,v in enumerate(vs):
 x,y,z=v.x,v.y,v.z
 if 1600<x<2590 and 546<abs(y)<756 and z>1.5:
  vs[i]=u.Vector(x,y+math.copysign(480.,y),z)
  n+=1
assert n>1000,n
u.GeometryScript_MeshEdits.set_all_mesh_vertex_positions(dyn,api.convert_array_to_vector_list(vs))
u.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dyn,mesh,u.GeometryScriptCopyMeshToAssetOptions(),u.GeometryScriptMeshWriteLOD())
b=mesh.get_editor_property('body_setup')
b.set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
b.set_editor_property('double_sided_geometry',True)
assert assets.save_loaded_asset(mesh,False)
u.log('FIT widened '+str(n))
