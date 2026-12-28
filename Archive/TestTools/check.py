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
