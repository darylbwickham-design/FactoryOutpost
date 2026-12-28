import os,sys,ctypes as c,subprocess,uuid,time,json,hashlib
from ctypes import wintypes as t
from pathlib import Path
root=Path(__file__).resolve().parent
name,kind,seconds=sys.argv[1:4]
assert name.isalnum() and kind in ('solo','plus','diag','extra')
consumer=kind in ('plus','extra')
game=root/('Consumer' if consumer else '')/'HWPlayQA'/('Diagnostic' if kind in ('diag','extra') else 'Game')
exe=game/'Engine/Binaries/Win64/FactoryGameSteam-Win64-Shipping.exe'
mods=game/'FactoryGame/Mods'
assert exe.resolve()==exe and exe.is_file()
assert sorted(p.name for p in mods.iterdir())==(['FactoryOutpost','FoundryLab','SML'] if consumer else ['FactoryOutpost','SML'])
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
for p in (root/'Stage/FactoryOutpost').rglob('*'):
 if p.is_file() and not (p.suffix=='.dll' and kind in ('diag','extra')):
  assert sha(p)==sha(mods/p.relative_to(root/'Stage'))
run=root/'Runs'/name
run.mkdir(parents=True)
profile=run/'User'
for key,rel in dict(USERPROFILE='Home',LOCALAPPDATA='Home/AppData/Local',APPDATA='Home/AppData/Roaming',TEMP='Temp',TMP='Temp').items():
 d=run/rel;d.mkdir(parents=True,exist_ok=True);os.environ[key]=str(d)
os.environ['HOMEDRIVE']='D:'
os.environ['HOMEPATH']=os.environ['USERPROFILE'][2:]
for k in list(os.environ):
 if k.lower().startswith('steam'): del os.environ[k]
profile.mkdir()
args=[str(exe),'../../../FactoryGame/FactoryGame.uproject',f'-UserDir={profile}','-SavesUseProjectSavedDir',f'-abslog={run}/Game.log']
args+='-NoSteam -NoSteamNetworking -Offline -NoEOS -NoMCP -NoCloud -NoAnalytics -NoSound -NoAudio -NoVoice -NoSplash -NoStartupMovies -NoLoadingScreen -NoCrashDialog -NoCrashReports -NoMessageBox -Unattended -Windowed -ForceRes -ResX=960 -ResY=540 -NoLogWindow -NoScreenMessages -FactoryOutpostProbe -FactoryOutpostValidate -FactoryOutpostExitAfterProbe -dx12 -RenderOffscreen -FactoryOutpostStartRegion=DuneDesert -FactoryOutpostCarrierFixture -FactoryOutpostNativeFixture'.split()
if name.startswith('Hub'):
 args.remove('-FactoryOutpostCarrierFixture')
 args.extend(['-FactoryOutpostOnboarding','-FactoryOutpostHubFixture'])
elif consumer: args.extend(['-FoundryReceipt','-FoundryPay'])
else: args+='-FactoryOutpostPaymentFixture -FactoryOutpostBeltFixture -FactoryOutpostSendFixture -FactoryOutpostCampaignFixture'.split()
args+=sys.argv[4:]+['-ExecCmds=t.MaxFPS 40,t.IdleWhenNotForeground 0']
H=t.HANDLE;D=t.DWORD;P=c.c_void_p;S=t.LPWSTR;B=t.BOOL;W=t.WORD
class Startup(c.Structure):
 _fields_=[('cb',D),('reserved',S),('desktop',S),('title',S),('place',D*7),('flags',D),('show',W),('res',W),('res2',P),('hin',H),('hout',H),('herr',H)]
class PI(c.Structure):
 _fields_=[('process',H),('thread',H),('pid',D),('tid',D)]
assert c.sizeof(Startup)==104
u=c.WinDLL('user32',use_last_error=True);k=c.WinDLL('kernel32',use_last_error=True)
def fn(api,rest,*types):
 api.restype=rest;api.argtypes=types;return api
def req(v):
 if not v:raise c.WinError(c.get_last_error())
 return v
desk='OutpostQA'+uuid.uuid4().hex
hd=req(fn(u.CreateDesktopW,H,S,S,P,D,D,P)(desk,None,None,0,0x10000000,None))
job=req(fn(k.CreateJobObjectW,H,P,S)(None,None))
info=c.create_string_buffer(144)
D.from_buffer(info,16).value=0x2008
D.from_buffer(info,40).value=1
req(fn(k.SetInformationJobObject,B,H,D,P,D)(job,9,info,144))
si=Startup();si.cb=c.sizeof(si);si.desktop=desk;si.flags=1;si.show=0
pi=PI();cmd=subprocess.list2cmdline(args)
start=time.time()
try:
 req(fn(k.CreateProcessW,B,S,S,P,P,B,D,P,S,P,P)(str(exe),c.create_unicode_buffer(cmd),None,None,False,0x08000404,None,str(exe.parent),c.byref(si),c.byref(pi)))
 try:
  req(fn(k.AssignProcessToJobObject,B,H,H)(job,pi.process))
  (run/'session.txt').write_text(f'{desk} PID {pi.pid}\n{cmd}\n')
  if fn(k.ResumeThread,D,H)(pi.thread)==0xffffffff:raise c.WinError(c.get_last_error())
  print('Started',name,pi.pid,flush=True)
  wait=fn(k.WaitForSingleObject,D,H,D)(pi.process,int(seconds)*1000)
  if wait==258 and name.startswith('Hub') and any((profile/'Saved/FactoryOutpost').glob('native-*.json')):
   wait=k.WaitForSingleObject(pi.process,330000)
  if wait!=0:
   req(fn(k.TerminateJobObject,B,H,D)(job,124))
   k.WaitForSingleObject(pi.process,10000)
  code=D()
  req(fn(k.GetExitCodeProcess,B,H,P)(pi.process,c.byref(code)))
  result={'wait':wait,'exit':code.value,'duration':round(time.time()-start,1)}
  (run/'exit.json').write_text(json.dumps(result))
  print(result)
 except:
  fn(k.TerminateProcess,B,H,D)(pi.process,125)
  raise
 finally:
  for h in (pi.thread,pi.process):fn(k.CloseHandle,B,H)(h)
finally:
 fn(k.CloseHandle,B,H)(job)
 fn(u.CloseDesktop,B,H)(hd)
