// Run with Node from Modules/FactoryOutpost. Read-only, no SDK or game needed.
// Decode the real RIF4 samples and compare the expensive seek against binary lookup.
'use strict';
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const started=performance.now();
const fs=require('fs'),b=fs.readFileSync('Content/Lance.bin');
const readMs=performance.now()-started;
assert.equal(createHash('sha256').update(b).digest('hex'),'fa4fb468eabf1bacdf69ba072d50e7241382ab8fbaf0316360123deac07a210c');
const beforeIndex=performance.now();
const I=new Int32Array(b.buffer,b.byteOffset,b.length/4),F=new Float32Array(b.buffer,b.byteOffset,b.length/4),anchors=[...I.slice(4,21)],spheres=anchors.slice(9);let at=81, chunks=[],groups=Array.from({length:5},()=>({v:0,t:0,c:0})),tracks=[],frames=[0,22,44,66,96,126,166,206,252];
for(let c=0;c<953;c++){let n=I[at++],m=I[at++],zone=I[at++],p=at;at+=8*n+m;let skip=(c<52&&c%13<3)||(c>=52&&c<64)||(c>=250&&c<=478)||c==480, g=c>=481&&c<=504?4:Math.max(0,Math.min(3,zone-4)),lo=99999,hi=-1,tints=new Set();for(let k=p;k<p+n*8;k+=8){lo=Math.min(lo,F[k+6]);hi=Math.max(hi,F[k+6]);tints.add(F[k+7])}chunks.push({c,p,n,m,g,skip,lo,hi,zone,tints:[...tints]});if(!skip){groups[g].v+=n;groups[g].t+=m/3;groups[g].c++}}
let first=at;for(let k=0;k<4767;k++){let n=I[at++];tracks.push({n,p:at});at+=14*n}
function pose(k,t){let {n,p}=tracks[k],l=0,h=n-1;while(l<h){let mid=(l+h+1)>>1;if(F[p+mid*14]<=t*30)l=mid;else h=mid-1}let a=p+l*14, d=F[a+14]-F[a], alpha=l==n-1||Math.abs(F[a+13]-F[a+27])>400||!d?0:(t*30-F[a])/d;return Array.from({length:13},(_,i)=>alpha?F[a+1+i]+(F[a+15+i]-F[a+1+i])*alpha:F[a+1+i])}
function shown(g,t){return g==0||t>[0,130,170,210,0][g]}

function points(c,t,callback){let {p,n}=chunks[c];let k=-1,m;for(let i=p;i<p+n*8;i+=8){if(F[i+6]!=k){k=F[i+6];m=pose(k,t)}let x=F[i],y=F[i+1],z=F[i+2],a=m[4]*x+m[5]*y+m[6]*z+m[7],d=m[0]*x+m[1]*y+m[2]*z+m[3],e=m[8]*x+m[9]*y+m[10]*z+m[11];if(e>=m[12]&&m[12]<99900)callback(a,d,e,k)}}

function rings(stage,heights,step=15) {
 const angles=Array.from({length:360/step},(_,j)=>j*step*Math.PI/180)
 const cuts=heights.map(z=>angles.map(a=>[1e7,-1]))
 for(let c=508;c<=511;c++){
  let {p,n,m,g}=chunks[c];if(!shown(g,frames[stage]))continue;
  const pos=new Float64Array(n*3),valid=new Uint8Array(n);
  let k=-1,matrix;
  for(let j=0;j<n;j++){
   let i=p+j*8;if(F[i+6]!=k){k=F[i+6];matrix=pose(k,frames[stage])}
   if(k===2435||spheres.includes(k)||matrix[12]>99900)continue;
   let x=F[i],y=F[i+1],z=F[i+2],t=3*j;
   for(let q=0;q<3;q++){let u=[4,0,8][q];pos[t+q]=matrix[u]*x+matrix[u+1]*y+matrix[u+2]*z+matrix[u+3]}
   valid[j]=pos[t+2]>=matrix[12];
  }
  for(let i=p+n*8;i<p+n*8+m;i+=3){
   let a=I[i],b=I[i+1],d=I[i+2];if(!valid[a]||!valid[b]||!valid[d])continue;
   a*=3;b*=3;d*=3;
   let l=Math.min(pos[a+2],pos[b+2],pos[d+2]),h=Math.max(pos[a+2],pos[b+2],pos[d+2]);
   for(let j=0;j<heights.length;j++){
    let z=heights[j];if(l>z||h<z)continue;
    let seg=[]
    function edge(p,q){if((pos[p+2]<z)==(pos[q+2]<z))return;let f=(z-pos[p+2])/(pos[q+2]-pos[p+2]);seg.push([pos[p]+(pos[q]-pos[p])*f,pos[p+1]+(pos[q+1]-pos[p+1])*f])}
    edge(a,b);edge(b,d);edge(d,a);if(seg.length!=2)continue;
    let [[x,y],[X,Y]]=seg
    angles.forEach((r,q)=>{let sn=Math.sin(r),cs=Math.cos(r),v=x*sn-y*cs,u=X*sn-Y*cs;if((v<0)==(u<0))return;let t=v/(v-u),dist=cs*(x+t*(X-x))+sn*(y+t*(Y-y));if(dist>0){let p=cuts[j][q];p[0]=Math.min(p[0],dist);p[1]=Math.max(p[1],dist)}})
   }
  }
 }
 return cuts;
}

const indexMs=performance.now()-beforeIndex;
assert.equal(at*4,b.length);
assert.deepEqual([...I.slice(0,4)],[0x52494634,30,4767,953]);
assert.equal(tracks.reduce((s,k)=>s+k.n,0),3511589);
const src=name=>fs.readFileSync('Source/FactoryOutpost/Private/'+name,'utf8').replaceAll('\r','');
const shell=src('OutpostShell.cpp'),layout=src('OutpostLayoutLibrary.cpp');
const published=shell.match(/double Roof\[\]=\{([^}]+)\}/)[1].split(',').map(Number);
assert.deepEqual(layout.match(/MotionEnds\[\]=\{([^}]+)\}/)[1].replaceAll('f','').split(',').map(Number),frames);
const tops=[];
for(let stage=1;stage<=8;stage++) {
  let z=-Infinity;
  for(let c=508;c<=511;c++)if(shown(chunks[c].g,frames[stage]))
    points(c,frames[stage],(x,y,h,k)=>{if(k!==2435&&!spheres.includes(k))z=Math.max(z,h)});
  assert.ok(Math.abs(z-published[stage])<2,'pose '+stage+' top '+z);
  tops.push(Math.round(z));
}
const cuts=rings(8,[4000.25,11000.25,19000.25,21000.25,22320.25],5);
assert.ok(cuts[0].every(([r])=>r>480&&r<510));
assert.ok(cuts[1].every(([r])=>r>1050&&r<1120));
assert.match(shell,/Arc\(1092\.,1430\.,10400\.,14300\.,24\)/);
assert.ok(cuts[2][0][1]<0 && cuts[2][24][1]>0 && cuts[2][60][1]>0);
assert.ok(cuts[3][24][1]<0 && cuts[3][60][1]>0 && cuts[4][60][1]>0);
// Sample the numeric arc fits directly from the implementation. Reconstruct
// individual oriented boxes, including their angular seams, in deck space.
const arcRows=[...shell.matchAll(/Arc\(([^;]+?)\);/g)].map(m=>m[1].split(',').map(s=>s.trim()));
const vessels=[...shell.matchAll(/FVector\((\d+),(1\d{4}),(1\d{4})\)/g)].map(m=>m.slice(1).map(Number));
assert.equal(vessels.length,9);
const shapeCounts=[];
for(let stage=0;stage<=8;stage++){
 const boxes=[];
 const cap=(r,z)=>{for(let i=0;i<8;i++)boxes.push([0,.98*r,.196*r,z-18,z,i*Math.PI/8])};
 const arc=(inner,outer,z0,z1,count,start=0,span=360)=>{
   assert.ok([inner,outer,z0,z1,count,start,span].every(Number.isFinite));
   assert.ok(inner<outer&&z0<z1&&count>0);
   const step=span/count;
   for(let i=0;i<count;i++)boxes.push([(inner+outer)/2,(outer-inner)/2,outer*Math.tan(step*Math.PI/360)+.5,z0,z1,(start+(i+.5)*step)*Math.PI/180]);
 };
 if(!stage)cap(501,21);
 else {
   let base=4;
   for(const row of arcRows) {
     const [inner,outer,low,high]=row;
     if(low==='Base'&&high==='124.'&&stage<5)continue;
     if(low==='124.'||low==='1760.'){if(stage<5)continue;if(low==='1760.')base=1800}
     if(high.startsWith('Base+')){
       const h=Number(high.slice(5));
       if(stage<({600:4,300:3,200:2})[h])continue;
       arc(+inner,+outer,base,base+h,+row[4]);base+=h;continue;
     }
     if(low==='FMath::Max(4.'){
       const h=Math.min(published[stage],3422)-522;
       arc(+inner,+outer,Math.max(4,h),h+504,+row.at(-1));continue;
     }
     if(low==='V.Y'){
       if(stage>=7)for(const [angle,l,h] of vessels)arc(+inner,+outer,l,h,+row[4],angle-11,22);
       continue;
     }
     if(+low>=14800&&stage<8||+low>=9600&&stage<7||+low>=3404&&stage<6)continue;
     if(row.some(x=>x.includes('Offset'))){
       for(const off of [0,180])arc(...row.slice(0,5).map(Number),Number(row[5].split('+')[0])+off,+row[6]);
       continue;
     }
     arc(...row.map(s=>s==='Base'?base:s==='Roof[6]'?published[6]:s==='Roof[8]'?published[8]:+s));
   }
   if(stage<=5)cap(525,published[stage]-6);
   if(stage===8)cap(479,17716);
 }
 const solid=(r,deg,z)=>boxes.some(([radius,x,y,lo,hi,angle])=>{
   const a=deg*Math.PI/180-angle;
   return lo<=z&&hi>=z&&Math.abs(r*Math.cos(a)-radius)<=x&&Math.abs(r*Math.sin(a))<=y;
 });
 shapeCounts.push(boxes.length);
 for(const [r,x,y,lo,hi] of boxes)if(lo>=3404){
   assert.ok(Math.hypot(r+x,y)<1800&&lo>=12870-9467&&hi<=12870+9467,'upper skip bound');
 }
 assert.equal(Math.max(...boxes.map(b=>b[4])),published[stage]-(stage>=1&&stage<=5?6:0));
 for(let deg=0;deg<360;deg++){
   assert.equal(solid(535,deg,100),stage>0);
   if(stage>=6){assert.equal(solid(0,deg,4800),false);assert.ok(solid(600,deg,4800))}
   if(stage>=7){assert.equal(solid(900,deg,11000),false);assert.ok(solid(1200,deg,11000))}
 }
 if(stage===8)for(const [j,z] of [[2,19000.25],[3,21000.25],[4,22320.25]]){
   for(const deg of [0,120,300]){
     const [lo,hi]=cuts[j][deg/5];
     if(hi<0)for(let r=0;r<1700;r+=10)assert.equal(solid(r,deg,z),false);
     else assert.ok(solid((lo+hi)/2,deg,z),'missing crown at '+deg+', '+z);
   }
 }
}
const source=src('OutpostEntrances.cpp');
const ends=[...source.matchAll(/\{(-?\d+)\.,(\d+)\.,(-\d+)\.\}/g)].map(m=>m.slice(1).map(Number));
assert.equal(ends.length,2);
const stairPoints=[];
points(250,0,(x,y,z)=>{if(z<-150&&Math.abs(y)<260)stairPoints.push([x,y,z])});
for (const [edge,half,top] of ends) {
  assert.ok(stairPoints.some(([x,y,z])=>Math.abs(x-edge)<1.5&&Math.abs(Math.abs(y)-half)<1&&Math.abs(z-top)<1.5));
  for(const ground of [-170,-190,-220,-235,-350,-1000,-1970]){
    let run=0,z=top;
    do {run+=34;z-=17} while (ground-8<z-18&&run<136);
    const tip=ground-8<z-18?ground-8:z-18;
    assert.ok(tip<=ground-8);
    assert.ok(run<=136 && half<750-156);
  }
}
let rearFeet=0,pads=0;
for(const line of src('OutpostDeck.inl').split('\n')){
  const row=line.match(/\), (\d+), (\d+), ([\d.-]+), ([\d.-]+),/);if(!row)continue;
  const [kind,id,x,y]=row.slice(1).map(Number);
  if(!(kind===1&&id>=88||kind===4))continue;
  if(kind===1)rearFeet++;else pads++;
  assert.ok(x>=-3537&&x<=-2301&&Math.abs(y)<=1849 || x>=-3752&&x<=-3537&&y>=-1000&&y<=-345);
  for(const deg of [0,45,90,180,277]){
    const a=deg*Math.PI/180,c=Math.cos(a),s=Math.sin(a),X=x*c-y*s,Y=x*s+y*c;
    assert.ok(Math.hypot(X*c+Y*s-x,Y*c-X*s-y)<1e-6);
  }
}
assert.deepEqual([rearFeet,pads],[26,12]);
assert.ok(layout.includes('Used[Bank]!=3')&&!layout.includes('-4358,-665'));
const models=src('OutpostPhysicalModels.cpp');
assert.ok(models.includes('if(Count==3)')&&models.includes('SM_V22Single'));
const ports=layout.match(/const float Y\[\] = \{([^}]+)\}/)[1].replaceAll('f','').split(',').map(Number);
const inletBox=layout.match(/Box\(FVector\(0,-(\d+),-290\),FVector\((\d+),(\d+),234\)/);
assert.equal(ports.length,6);
for(let mask=0;mask<64;mask++){
  const active=ports.filter((y,i)=>mask&(1<<i));
  const spans=active.map(y=>[y-Number(inletBox[1]),y+Number(inletBox[3])]);
  for(const sign of [-1,1])if(active.filter(y=>Math.sign(y)==sign).length===3)
    spans.push([sign*1150-665,sign*1150+665]);
  for(const y of ports)assert.equal(spans.some(([l,h])=>y>=l&&y<=h),active.includes(y));
  for(const [l,h] of spans)assert.ok(l>256||h<-256,'blocked entrance');
}
const seek=(target,binary)=>{
 let ix=[],comparisons=0;
 for(let {p,n} of tracks){
   let a=0,h=n;
   if(binary)while(a+1<h){comparisons++;let mid=(a+h)>>1;if(F[p+mid*14]<=target)a=mid;else h=mid}
   else while(a+1<n&&F[p+14*(a+1)]<=target){a++;comparisons++}
   ix.push(a)
 }
 return {ix,comparisons}
};
for(const t of [...frames,4.47,21.43,130.01,170.01,210.01,248,0])assert.deepEqual(seek(t*30,true).ix,seek(t*30,false).ix);
function sample(binary){
 const times=[];let comparisons;
 for(let i=0;i<9;i++){
  const t=performance.now();comparisons=seek(7560,binary).comparisons;times.push(performance.now()-t)
 }
 return {comparisons,medianMs:+times.sort((a,b)=>a-b)[4].toFixed(3)}
}
const carrier=src('OutpostCarrierComponent.cpp'),world=src('OutpostWorldState.cpp'),display=src('OutpostDisplay.cpp');
assert.ok(!world.includes('TActorIterator<AFGBuildable> It(GetWorld()); It; ++It)'));
assert.ok(world.includes('!V.PlayingRequestedMovement')&&world.includes('OutpostServerSeconds(GetWorld())'));
assert.ok(!display.includes('OutpostSettle(')&&!display.includes('->Settle('));
assert.ok(display.indexOf('if (!Rig->Prepared.IsReady()) return false;')<display.indexOf('Rig->Load(Frame,Artifact)'));
assert.ok(carrier.includes('DOREPLIFETIME(UOutpostCampaignSite,Settlement)'));
assert.equal(src('OutpostRig.inl').includes('Shell.bEnableCollision=false;'),true);
const provider=src('OutpostProvider.cpp');
assert.ok(!provider.match(/Highwater|Overtime/));
assert.ok(provider.includes('StartupSelection()')&&provider.includes('GetOwnerModReference()'));
assert.ok(provider.includes('Grant.Fields.Contains')&&provider.includes('Grant.Targets.Contains')&&provider.includes('Writes.Contains(Key)'));
assert.ok(provider.includes('Count!=1')&&provider.includes('Frozen->Stamp.Campaign!=Def->Selection'));
assert.ok(world.includes('ProfileFingerprint!=Hash'));
assert.ok(shell.includes('OverlapAnyTestByObjectType')&&shell.includes('1800.,1800.,9467.'));
assert.ok(shell.includes('Support->ComponentTags.Add(TEXT("FactoryOutpost.Physical"))'));
assert.ok(src('OutpostMilestone.cpp').includes('SetTimerForNextTick')&&!src('OutpostMilestone.cpp').includes('ClearShoppingList'));
console.log(JSON.stringify({rigBytes:b.length,readMs:+readMs.toFixed(2),indexMs:+indexMs.toFixed(2),
  tops,shapeCounts,entrances:ends,rearFeet,pads,masks:64,linear:sample(false),binary:sample(true),
  note:'Offline JS geometry and lookup measurements only. No UE conversion, cook, physics or gameplay.'},null,2));
