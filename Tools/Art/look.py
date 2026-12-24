import unreal as u, math, os
V=u.Vector
path=u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
a=u.get_editor_subsystem(u.EditorActorSubsystem)
l=u.get_editor_subsystem(u.LevelEditorSubsystem)
l.new_level('/Game/View')
def spawn(cls,pos):
 return a.spawn_actor_from_class(cls,V(*pos))
def obj(asset,pos=(0,0,0),yaw=0,scale=(1,1,1)):
 m=u.load_asset(asset if asset.startswith('/') else '/FactoryOutpost/Models/SM_'+asset)
 assert m,asset
 actor=a.spawn_actor_from_object(m,V(*pos),u.Rotator(0,0,yaw))
 actor.set_actor_scale3d(V(*scale))
 u.log('STUDY '+asset+' '+str(actor.get_actor_bounds(False)))
 return actor


deck=obj('/FactoryOutpost/Works/SM_R10_Deck_94fa5c5b1')
deck.static_mesh_component.set_material(0,u.load_asset('/FactoryOutpost/Works/M_OutpostPaint'))
obj('V22Cradle',(2450,4243.52448,680),150)
obj('/Game/Study_SK_Tradingpost',(2450,4243.52448,680),150)
obj('V22Left');obj('V22Right')
for y in [-1550,-1150,-750,750,1150,1550]:obj('/Game/Study_SM_Input_01',(-4300,y,0),90)
obj('V22Privacy',(2125,-865,5))
obj('OutpostLocker',(1890,-917,49))
obj('/Game/Study_WorkbenchIntegrated_static_LOD0',(1918,786,-24),180)
obj('/Game/Study_StoragePlayer_static',(2310,852,6),180)
for p in [(2040,-520,310),(2040,520,310)]:
 lamp=spawn(u.PointLight,p).get_component_by_class(u.PointLightComponent)
 lamp.set_editor_property('intensity',100)
for yaw,intensity in [(8,6),(-175,5),(-65,3)]:
 sun=spawn(u.DirectionalLight,(1000,0,2500))
 sun.set_actor_rotation(u.Rotator(0,-32,yaw),False)
 light=sun.get_component_by_class(u.DirectionalLightComponent)
 light.set_editor_property('intensity',intensity)
 light.set_editor_property('cast_shadows',False)

views=[('Exterior',(5800,1050,1450),(2070,0,210)),('Ship',(6110,6600,4100),(1780,3085,541)),('Shop',(2100,50,180),(2090,880,145)),('Crew',(1840,70,180),(1990,-929,136)),('Front',(3840,45,163),(1740,0,170)),('Rear',(-6480,210,960),(-4000,0,125))]
u.EditorPythonScripting.set_keep_python_script_alive(True)
w=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
cap=spawn(u.SceneCapture2D,(0,0,3000))
comp=cap.get_component_by_class(u.SceneCaptureComponent2D)
rt=u.RenderingLibrary.create_render_target2d(w,1100,620,u.TextureRenderTargetFormat.RTF_RGBA8)
rt.set_editor_property('target_gamma',2.65)
comp.set_editor_property('texture_target',rt)
comp.set_editor_property('capture_source',u.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
comp.set_editor_property('fov_angle',80)
f=-40
def tick(dt):
 global f
 f+=1
 if f<0:
  if f==-1199:cap.set_actor_location_and_rotation(V(*views[0][1]),u.MathLibrary.find_look_at_rotation(V(*views[0][1]),V(*views[0][2])),False,True)
  return
 if f%24==1:
  name,p,t=views[f//24]
  cap.set_actor_location_and_rotation(V(*p),u.MathLibrary.find_look_at_rotation(V(*p),V(*t)),False,True)
 if f%24==16:
  comp.capture_scene()
  u.log("STUDY loc "+str(cap.get_actor_location()))
 if f%24==23:
  name=views[f//24][0]
  u.RenderingLibrary.export_render_target(w,rt,path,name+'.png')
  if f>137:
   u.unregister_slate_post_tick_callback(handle)
   u.EditorPythonScripting.set_keep_python_script_alive(False)
handle=u.register_slate_post_tick_callback(tick)
