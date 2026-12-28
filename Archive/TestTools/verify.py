import json,re,hashlib,zipfile,sys
from pathlib import Path
r=Path(__file__).resolve().parent
z=Path(sys.argv[1])
def sha(b):return hashlib.sha256(b).hexdigest().upper()
ver=json.loads(Path(str(z)+'.verification.json').read_text('utf-8-sig'))
assert sha(z.read_bytes())==ver['sha256']
with zipfile.ZipFile(z) as p:
 assert set(p.namelist())==set(ver['payload']) and len(p.namelist())==7
 for f,digest in ver['payload'].items():
  assert sha(p.read(f))==digest
  for loc in (r/'HWPlayQA/Game',r/'Consumer/HWPlayQA/Game'):
   assert sha((loc/'FactoryGame/Mods'/f).read_bytes())==digest
manifest={'package':ver,'runs':{}}
def load(p):return json.loads(p.read_text('utf-8-sig'))
for run in sorted((r/'Runs').iterdir()):
 log=(run/'Game.log').read_text('utf-8',errors='replace')
 saved=run/'User/Saved'
 files=sorted((saved/'FactoryOutpost').glob('native-*.json'),key=lambda p:int(p.stem.split('-')[-1]))
 reports=[load(p) for p in files]
 mods=sorted(re.findall(r'Mounting Mod plugin (\w+)',log))
 data={'exit':load(run/'exit.json') if (run/'exit.json').exists() else 'running','mods':mods,'audio_disabled':'Audio Device Manager not initializing due to all audio being disabled' in log,'steam_disabled':'Steam subsystem has been disabled by command line' in log,'desktop_fixture':'Successfully hooked function UFGGameUserSettings::IsRunningOnSteamDeckOrConsole' in log,'reports':len(files),'native_replacements':'Native HUB and elevator descriptors now construct' in log}
 for f in saved.glob('Foundry*.txt'):
  data[f.stem]=f.read_text('utf-8-sig')
 data['planErrors']=[x.split('world plan: ')[-1] for x in log.splitlines() if 'Factory Outpost world plan: ' in x]
 data['fixtureModule']=('FoundryLab' if run.name=='FoundryPacked' else 'FactoryOutpost') if data['desktop_fixture'] else None
 if reports:
  a,b=reports[0],reports[-1]
  data["registeredPorts"]=sorted(p['name'] for x in b['buildings'] for p in x.get('ports',[]) if p.get('registered'))
  data['poseSamples']=[dict(t=round(rep['time'],3),pose=rep['settledRifts'][0]['pose'],target=next((v['to'] for v in rep.get('visualStates',[]) if v['site']==rep['settledRifts'][0]['site']),None)) for rep in reports if rep.get('settledRifts')]
  data['profileChecksAll']=all(rep.get('profileChecksPassed') for rep in reports)
  data['poses']=sorted(set(x['pose'] for y in reports for x in y.get('settledRifts',[])))
  data['buildings']=[dict(model=x['class'].split('/')[-1],ready=x.get('outpostModelReady'),parts=x.get('outpostPhysicalParts'),ports=len(x.get('ports',[]))) for x in b['buildings']]
  for key in 'nativePartialPaymentTest nativeBenchTogglePassed nativeInputMovePassed nativeBeltSetupPassed'.split():
   if key in a:data[key]=a[key]
  for key in 'buildingProfile progressionProfile profileFingerprint siteCount nativeCommitSerial nativeSendPassed nativeSendPending nativeBeltFlowPassed campaignHistory campaignShipments campaignCompleted campaignEndingOpened completed phase target hubUpgradeAndShipPassed integratedBenchCraftPassed nativeShipDepartedAndReturned hubFixtureTimedOut settledRifts visualStates'.split():
   if key in b:data[key]=b[key]
  if 'hubUpgradeChecks' in b:data['upgrades']=[x.get('levelAfter') for x in b['hubUpgradeChecks'] if x.get('paid') and x.get('purchased') and x.get('levelAfter')!=x.get('levelBefore')]
  if 'campaignHistory' in b:
   data['serials']=[x['commitSerial'] for x in b['campaignHistory']]
   data['nativePhases']=sorted(set(y.get('phase','').split('_')[-1] for y in reports))
 manifest['runs'][run.name]=data
 print(run.name, str(data['exit']),mods,'audio off',data['audio_disabled'],'Steam off',data['steam_disabled'],'fixture',data['desktop_fixture'],'reports',data['reports'],'shipments',data.get('serials'),'upgrades',data.get('upgrades'),'complete',data.get('completed'),data.get('FoundryReceipt',''),data.get('FoundryPayment',''))
(r/'results.json').write_text(json.dumps(manifest,indent=2))

m=manifest['runs']
for name,run in m.items():
 assert run['audio_disabled'] and run['steam_disabled']
 assert run['mods']==(['FactoryOutpost','FoundryLab','SML'] if name.startswith('Foundry') else ['FactoryOutpost','SML'])
for name in ('HubStandalone','Standalone','FoundryBase'):
 assert m[name]['exit']['exit']==124 and not m[name]['desktop_fixture'] and m[name]['native_replacements']
n=m['NativeDiagnostic']
assert n['serials']==[1,2,3,4,5] and n['nativeCommitSerial']==7 and n['completed'] and n['target']=='None'
assert n['nativePartialPaymentTest']['passed'] and n['nativeBenchTogglePassed'] and n['nativeBeltFlowPassed'] and n['nativeInputMovePassed'] and n['nativeBeltSetupPassed']
assert n['campaignEndingOpened'] and n['campaignCompleted'] and n['profileFingerprint']=='factoryoutpost.vanilla.1'
hull=n['settledRifts'][0]
assert hull['pose']==8 and hull['bodies']==4 and hull['drum'] and hull['upperFin'] and not hull['boreBlocked'] and not hull['crownGapBlocked']
h=m['HubDiagnostic']
assert h['upgrades']==[1,2,3,4,5,6] and h['integratedBenchCraftPassed'] and h['hubUpgradeAndShipPassed'] and h['nativeShipDepartedAndReturned']
assert m['FoundryService']['planErrors'] and not m['FoundryService']['profileFingerprint']
for k in ('HubDiagnostic','NativeDiagnostic','FoundryWorkshop','FoundryLoose','FoundryPacked'):
 v=m[k]
 assert v['exit']['exit']==0 and v['profileChecksAll'] and v['desktop_fixture'] and not v['planErrors'],k
 if k.startswith('Foundry'):
  assert v['FoundryReceipt'].startswith('Valid=1') and v['FoundryPayment'].startswith('Valid=1') and v['progressionProfile']=='FoundryLab.Progression'
  assert v['registeredPorts']==['Input'+str(i) for i in range(1,7 if k=='FoundryWorkshop' else 6)]
  if k!='FoundryWorkshop':
   assert v['settledRifts'][0]['pose']==2 and v['settledRifts'][0]['pending']==-1
assert m['FoundryLoose']['profileFingerprint']==m['FoundryPacked']['profileFingerprint']!=m['FoundryWorkshop']['profileFingerprint']
print('All expected outcomes verified including explicitly tracked failures and timeouts.')
