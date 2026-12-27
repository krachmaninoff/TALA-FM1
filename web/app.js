import { simulatorSaves, maxFileSize } from './saves.js';

const $ = (s) => document.querySelector(s);
const saves=simulatorSaves(message=>$('#storage-error').textContent=message);
const fileStatus=$('#file-status'), backupFile=$('#backup-file');
$('#download').addEventListener('click',()=>{
  try{
    const link=document.createElement('a');
    link.download='tala-simulator.json';
    link.href=URL.createObjectURL(new Blob([saves.backup()],{type:'application/json'}));
    setTimeout(()=>URL.revokeObjectURL(link.href),60000);
    link.click();
    fileStatus.textContent='Backup requested. Check your downloads.';
  }catch(e){fileStatus.textContent=e.message;}
});
$('#restore').addEventListener('click',()=>backupFile.click());
backupFile.addEventListener('change',async()=>{
  const file=backupFile.files[0];
  backupFile.value='';
  if(!file)return;
  try{
    if(file.size>maxFileSize)throw Error('Backup file is too large.');
    const ok=saves.restore(await file.text(),count=>confirm(
      `Replace ALL simulator saves on this site with ${count} saved objects from this file? Empty slots will be cleared. The page will reload and unsaved edits will be lost.`));
    fileStatus.textContent=ok?'Restored. Reloading…':'Restore cancelled.';
    if(ok)location.reload();
  }catch(e){fileStatus.textContent=`Restore failed: ${e.message}`;}
});
const svg = $('#panel');
const NS = 'http://www.w3.org/2000/svg';
const noteNames = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
const modes = ['Riyaz', 'Drone', 'Live', 'Compose', 'Explore'];
const fxNames = ['Reverb', 'Delay', 'EQ', 'Chorus', 'Phaser', 'Tremolo'];
const codes = ['KeyZ','KeyS','KeyX','KeyD','KeyC','KeyF','KeyV','KeyB','KeyH','KeyN','KeyJ','KeyM',
  'KeyQ','Digit2','KeyW','Digit3','KeyE','Digit4','Digit5','KeyT','Digit6','KeyY','Digit7','KeyU','KeyI','Digit9','KeyO'];
const PLAY=10, REC=11, panicMask=(1<<PLAY)|(1<<REC);
const keyElements = [], buttonElements = [], owners = new Map(), buttonOwners = new Map();
let ctx, node, ready = false, loading = false, frameCount = 0, selectedMIDI;
let master = 2200, currentState = [], buttonMask = 0;
const canvas = $('#screen'), graphics = [canvas, $('#large-screen canvas')].map((c) => c.getContext('2d'));
const pixels = new ImageData(240, 240);
const pending=[];
const post = (m) => {
  if(ready) node.port.postMessage(m);
  else if(loading) pending.push(m);
};
const keyPost = (key, velocity) => post({ type:'app', part:'tala', op:'key', key, velocity });
const buttonsPost = (mask,panic=false) => post({type:'app',part:'tala',op:'buttons',mask,panic});
function el(tag, attrs, parent = svg) {
  const e = document.createElementNS(NS, tag);
  for (const [k,v] of Object.entries(attrs)) e.setAttribute(k, v);
  parent.append(e);
  return e;
}
function text(x, y, label, parent = svg, cls = 'panel-label') {
  const e = el('text', { x,y,class:cls }, parent); e.textContent=label; return e;
}
function rect(x,y,width,height,rx,cls,parent) { return el('rect',{x,y,width,height,rx,class:cls},parent); }
function noteOn(key, owner) {
  if (paused) return;
  if (!owners.has(key)) owners.set(key,new Set());
  const group=owners.get(key);
  if (group.has(owner)) return;
  const first=!group.size; group.add(owner);
  if (first) keyPost(key,+$('#velocity').value);
  keyElements[key].classList.add('held');
  keyElements[key].setAttribute('aria-pressed','true');
}
function noteOff(key, owner) {
  const group=owners.get(key);
  if (!group) return;
  group.delete(owner);
  if (group.size) return;
  owners.delete(key); keyPost(key,0);
  keyElements[key].classList.remove('held');
  keyElements[key].setAttribute('aria-pressed','false');
}
function showButton(bit,down) {
  buttonElements[bit].classList.toggle('held',down);
  buttonElements[bit].setAttribute('aria-pressed',String(down));
}
function buttonOn(bit,owner) {
  if (paused) return;
  if (!buttonOwners.has(bit)) buttonOwners.set(bit,new Set());
  buttonOwners.get(bit).add(owner);
  if (buttonMask & (1<<bit)) return;
  buttonMask |= 1<<bit;
  if ((buttonMask & panicMask)===panicMask) return panic();
  buttonsPost(buttonMask);
  showButton(bit,true);
}
function buttonOff(bit,owner) {
  const group=buttonOwners.get(bit);
  if (!group?.delete(owner) || group.size) return;
  buttonOwners.delete(bit);buttonMask &= ~(1<<bit);
  buttonsPost(buttonMask);
  showButton(bit,false);
}
function holdable(g,down,up) {
  g.addEventListener('pointerdown',(e)=>{
    if (e.button!==0) return;
    e.preventDefault();g.setPointerCapture(e.pointerId);down(e.pointerId);
  });
  for (const event of ['pointerup','pointercancel','lostpointercapture'])
    g.addEventListener(event,(e)=>up(e.pointerId));
  g.addEventListener('keydown',(e)=>{if(e.key==='Enter'){e.preventDefault();if(!e.repeat)down('focus');}});
  g.addEventListener('keyup',(e)=>{if(e.key==='Enter'){e.preventDefault();up('focus');}});
  g.addEventListener('blur',()=>up('focus'));
}

rect(18,18,1024,601,29,'body-line');
for (const x of [38,1022]) for (const y of [38,599]) {
  el('circle',{cx:x,cy:y,r:3,class:'fine-line'});el('line',{x1:x-2,y1:y-2,x2:x+2,y2:y+2,class:'fine-line'});
}
rect(306,50,264,264,15,'body-line');
function knob(x,y,label,role,help) {
  const g=el('g',{class:'ctl knob',tabindex:0,role:'slider','aria-label':help,
    'aria-valuemin':role==='master'?0:-9999,'aria-valuemax':role==='master'?100:9999,
    'aria-valuenow':role==='master'?Math.round(master/40.96):0});
  text(x,y-38,label,g);
  el('circle',{cx:x,cy:y,r:27,class:'knobface'},g);
  for (let n=-135;n<=135;n+=45) {
    const r=n*Math.PI/180;
    el('line',{x1:x+32*Math.sin(r),y1:y-32*Math.cos(r),x2:x+35*Math.sin(r),y2:y-35*Math.cos(r),class:'fine-line'},g);
  }
  const ind=el('line',{x1:x,y1:y-19,x2:x,y2:y-8,class:'ind'},g);
  el('circle',{cx:x,cy:y,r:39,fill:'transparent'},g);
  let value=0, angle=role==='master'?-135+master/4096*270:-30;
  const draw=()=>ind.setAttribute('transform',`rotate(${angle} ${x} ${y})`);
  draw();
  const turn=(n)=>{
    if (paused) return;
    if (role==='master') {
      master=Math.max(0,Math.min(4096,master+n*48));
      post({type:'master',value:master}); angle=-135+master/4096*270;g.setAttribute('aria-valuenow',Math.round(master/40.96));
    } else {
      post({type:'enc',role,n});value+=n;angle+=n*8;g.setAttribute('aria-valuenow',value);
    }
    draw();
  };
  g.addEventListener('wheel',(e)=>{e.preventDefault();turn(e.deltaY<0?1:-1);},{passive:false});
  g.addEventListener('keydown',(e)=>{
    const d=['ArrowUp','ArrowRight'].includes(e.key)?1:['ArrowDown','ArrowLeft'].includes(e.key)?-1:0;
    if(d){e.preventDefault();turn(d*(e.shiftKey?10:1));}
  });
  let drag;
  g.addEventListener('pointerdown',(e)=>{if(e.button)return;e.preventDefault();g.focus({preventScroll:true});g.setPointerCapture(e.pointerId);drag={id:e.pointerId,x:e.clientX,y:e.clientY,last:0};});
  g.addEventListener('pointermove',(e)=>{
    if(!drag||drag.id!==e.pointerId)return;
    const step=Math.round((drag.y-e.clientY+e.clientX-drag.x)/7);
    if(step!==drag.last){turn(step-drag.last);drag.last=step;}
  });
  g.addEventListener('pointerup',(e)=>{
    if(!drag||drag.id!==e.pointerId)return;
    if(!drag.last && Math.hypot(e.clientX-drag.x,e.clientY-drag.y)<5){const box=g.getBoundingClientRect();turn(e.clientX<box.x+box.width/2?-1:1);}
    drag=null;
  });
  g.addEventListener('pointercancel',()=>{drag=null;});
  return g;
}
knob(110,106,'MASTER','master','Master volume');knob(220,106,'SELECT',0,'Select mode or effect page');
knob(110,224,'PRESET',2,'Preset instrument');knob(220,224,'ALGO',1,'Scale selection');
for(let i=0;i<4;i++)knob(642+i*106,106,`K${i+1}`,3+i,`K${i+1}, assignment on instrument screen`);
function button(x,y,w,h,label,bit,help) {
  const g=el('g',{class:'ctl button',tabindex:0,role:'button','aria-label':help||label,'aria-pressed':'false','data-bit':bit});
  rect(x,y,w,h,7,'control-face',g);text(x+w/2,y+h/2+5,label,g);
  el('circle',{cx:x+w-9,cy:y+9,r:bit===PLAY||bit===REC?3.5:1.9,class:'led'},g);
  buttonElements[bit]=g;holdable(g,(id)=>buttonOn(bit,id),(id)=>buttonOff(bit,id));
}
button(73,285,79,31,'OCT −',12,'Octave down');button(178,285,79,31,'OCT +',13,'Octave up');
const labels=['FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY','REC'];
const helps=['Effects rack','Context action','Hold to bend','Motion; hold for Expression','Scale group, interval or Compose lane; hold for record settings in Compose','Clock source while stopped',
  'Return home or leave effects','Undo; hold for Sessions','Backing drone; hold for mixer','Fill, or lane while Compose is stopped','Play or stop, Space','Record in Compose, panic elsewhere, R'];
for(let i=0;i<12;i++)button(608+(i%6)*64,181+Math.floor(i/6)*68,51,43,labels[i],i,helps[i]);
const shortcuts=['KeyA','KeyG','ShiftLeft','KeyL','KeyK','KeyP','Home','Backspace','BracketLeft','BracketRight','Space','KeyR','Minus','Equal'];
const caps=['A','G','Shift','L','K','P','Home','Backspace','[',']','Space','R','−','='];
function mapRows(id,rows) {
  const list=$(id);
  list.replaceChildren();
  for(const [name,action,cap] of rows){
    const term=document.createElement('dt'),desc=document.createElement('dd');
    term.textContent=name;desc.textContent=action;
    if(cap){const k=document.createElement('kbd');k.textContent=cap;desc.append(k);}
    list.append(term,desc);
  }
}
const overlays=['','Expression','Sessions','Favorites','Factory','Backing mix','Tanpura','Reed','Record settings'];
const grids=['Off','1/4','1/8','1/16','1/8T'], countIns=['None','Four clicks','One cycle'];
const loopVoices=['Auto · played voice','Harmonium','Bansuri','Sitar','Vowel','Pad','Sarod','Santoor','Veena','Sarangi','Shehnai','Ravanhatta','Dotara','Jaltarang'];
const initialState=()=>Array(50).fill(0);
function updateMap(s){
  const [mode,fx,page,running,fill,,,,,bend,clock,split,,,,lane,lost,overlay,slot,art,orn,depth,rate,glide,velocity]=s;
  const [rec,grid,leadin,remaining,,voice,full,,interval,tuning,sa]=s.slice(25);
  const compose=mode===3&&!fx, armed=rec===2, capture=rec===3||rec===4;
  const backing=overlay>=5&&overlay<=7, settings=overlay===8;
  const erase=slot?'Drum edits':'Melody';
  let names=fx?[['Level','Decay','Tone','Type'],['Level','Time','Feedback','Type'],['Low','Mid','High','Frequency'],['Mix','Rate','Depth','Width'],['Mix','Rate','Depth','Feedback'],['Depth','Rate','Shape','Width']][page]:mode===1?['Sa','Latched keys','Backing','Pluck rate']:['Sa','Rhythm',clock?'External tempo':'Tempo','Drum level'];
  if(bend)names[0]='Bend range';
  let select=fx?'Effect page':'Playing mode',preset='Instrument',algo='Pitch collection',values=[];
  if(overlay===1){
    names=['Articulation','Glide','Depth','Rate'];
    values=[['Poly','Legato','Slide'][art],art===2?`${glide*10} ms`:'Slide only',depth,rate];
    if(bend){names[0]='Bend range';values[0]=`${bend/100} st`;}
    select='Ornament · '+['None','Andolan','Gamak','Vibrato'][orn];
    preset='Voice';algo='Velocity · '+['Normal','Soft','Firm','Fixed'][velocity];
  }else if(backing){
    names=[['Tanpura level','Reed level','Tanpura pan','Reed pan'],['Speed','Jawari','Decay','Humanize'],['Bellows speed','Bellows depth','Detune','Brightness']][overlay-5];
    const first=36+(overlay-5)*4;
    values=s.slice(first,first+4).map(n=>`${n}%`);
    select='Mix / Tanpura / Reed';
    algo=`Tune ±100 cents · ${tuning>0?'+':''}${tuning}`;
  }else if(settings){
    names=['Grid','Count-in','Loop voice','Erase'];
    values=[grids[grid],countIns[leadin],loopVoices[voice],erase];
    select=preset=algo='—';
  }else if(overlay>=2){
    names=overlay===2?['Name position','Letter','—','—']:['—','—','—','—'];
    select=['Slot','Pair','Patch'][overlay-2]+' '+(slot+1);
    preset=algo='—';
  }
  const context=names.map((n,i)=>n==='—'?'':`K${i+1} ${n}`).filter(Boolean);
  if(overlay>=2 && select!=='—')context.unshift('SELECT '+select);
  $('#context').textContent=context.join('   ·   ');
  names.forEach((name,i)=>{knobHints[i].textContent=name;});
  $('#map-mode').textContent=overlays[overlay] || modes[mode]+(mode===3?(lane?' / Drums':' / Melody'):'')+(fx?' / '+fxNames[page]:'');
  mapRows('#knobs',[['MASTER','Output level'],['SELECT',select],['PRESET',preset],['ALGO',algo],...names.map((n,i)=>['K'+(i+1),values.length?`${n} · ${values[i]}`:n])]);
  const sel=lost?'Acknowledge clock loss':fx?'Toggle bypass':['No action','Clear latches',split?'Restore full keys':'Split tabla pads',running||armed||lane?'No action':'Rest / tie held note','No action'][mode];
  const actions=[fx?'Close rack':'Open rack',sel,'Hold to bend · K1 range','Motion · hold Expression',
    compose?'Lane · hold Record settings':mode===1&&!fx?'Backing interval':'Next scale group',running?'Stop to change clock':'Clock source',
    fx?'Close rack':'Return to Riyaz','Undo · hold Sessions','Cycle · hold Backing mix',
    compose&&!running?'Switch lanes':fill?'Cancel fill':'Cue one-shot fill',
    running?'Stop':clock?'External start':armed?(leadin?'Count in → REC / DUB':'Start REC / DUB'):compose?'Play · audition keys':'Play',
    !compose||overlay?'Panic':capture?'End capture · keep playing':armed?'Disarm':running?'Start REC / DUB':'Arm recording','Octave down','Octave up'];
  if(overlay)actions[6]='Exit '+overlays[overlay];
  if(overlay===1){
    for (const i of [0,1,4,5])actions[i]='—';
    actions[3]='Exit Expression';actions[7]='Hold for Sessions';
  }
  if(overlay>=2){
    for (const i of [0,1,2,3,4,5,7,8,9,12,13])actions[i]='—';
    if(!running&&!backing)actions[PLAY]='—';
    if(backing){
      actions[4]='Interval · '+['Pa','Ma','Ni','Sa'][interval];
      actions[8]='Cycle backing';
      actions[2]='Hold to bend';
    }else if(settings){
      actions[1]=running?'Stop to erase':`${s[48]?'Confirm':'Twice:'} erase ${erase.toLowerCase()}`;
      actions[7]='Undo after exit';
    }else{
      actions[4]='Next: '+overlays[overlay===4?2:overlay+1];
      actions[1]=['Twice: recall slot','Recall pair','Twice: load patch'][overlay-2];
      actions[7]=['Twice: save slot','Pin scale / rhythm','—'][overlay-2];
    }
  }
  $('#map-help').textContent=backing?`Sa ${(sa/1000).toFixed(2)} Hz · SELECT changes page. HOME exits.`:
    settings?'Stop, choose with K4, then press SEL twice. HOME exits. Tap SAVE to undo.':
    compose&&!overlay?(capture?'Recording live. Tap REC to return to audition.':armed?(running?'Counting in. Recording starts after the last click.':'ARM · Release REC before PLAY. Press both together for panic.'):running?'Keys audition without writing. Tap REC to record.':'STEP · Tap REC, release it, then PLAY to record. Hold K for settings (600 ms).'):
    'Hold 600 ms: L for Expression, Backspace for Sessions or [ for Backing mix.';
  const rows=actions.map((action,i)=>[labels[i]||['OCT −','OCT +'][i-12],action,caps[i]]);
  mapRows('#actions',[0,1,4,5,6,7,3].map(i=>rows[i]));
  mapRows('#performance',[PLAY,REC,9,8,2,12,13].map(i=>rows[i]).concat([['PANIC','PLAY + REC','Esc']]));

  const transport=mode===3?['STEP · STOPPED','PLAY · AUDITION',remaining?`ARM · COUNT-IN ${remaining}`:'ARM','REC','DUB'][rec]:running?'PLAYING':'STOPPED';
  const title=overlays[overlay] || (fx?fxNames[page]:modes[mode]);
  const engine=$('#engine-status');
  if(ready)engine.lastChild.textContent=`${title} / ${transport}${compose&&full?' · FULL':''}${fill?' · FILL ARMED':''}`.toUpperCase();
  engine.dataset.transport=armed?'arm':capture?'rec':running?'play':'stop';
  buttonElements[PLAY].querySelector('text').textContent=running?'STOP':'PLAY';
  for(const bit of [PLAY,REC])buttonElements[bit].setAttribute('aria-label',`${labels[bit]}: ${actions[bit]}, ${caps[bit]}`);
  buttonElements[REC].classList.toggle('armed',armed);
}
const knobHints=Array.from({length:4},(_,i)=>text(642+i*106,158,'',svg,'panel-label assignment'));
updateMap(initialState());
rect(52,373,956,209,14,'tray');
const whites=[0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
const blacks=[1,3,5,8,10,13,15,17,20,22,25];
const pitch=56.9;
function key(k,x,y,w,h,isBlack) {
  const n=53+k,name=noteNames[n%12]+(Math.floor(n/12)-1),shortcut=codes[k].replace('Key','').replace('Digit','');
  const g=el('g',{class:`ctl key ${isBlack?'black':'white'}`,tabindex:0,role:'button','aria-label':`${name}, computer key ${shortcut}`,'aria-pressed':'false','data-key':k});
  rect(x,y,w,h,w/2,'keyface',g);text(x+w/2,y+h-26,name,g,'panel-label');text(x+w/2,y+h-11,shortcut,g,'panel-label panel-note');
  keyElements[k]=g;holdable(g,(id)=>noteOn(k,'p'+id),(id)=>noteOff(k,'p'+id));
}
whites.forEach((k,i)=>key(k,69+i*pitch,454,44,114,false));
blacks.forEach((k)=>{
  const before=whites.filter((w)=>w<k).length-1;
  key(k,69+(before+.5)*pitch,388,44,55,true);
});
text(530,600,'F3 — G5  /  27 TOUCH KEYS',svg,'panel-label panel-note');

function framebuffer(fb) {
  const d=pixels.data;
  for(let i=0;i<fb.length;i++) {
    const raw=fb[i],v=(raw>>8)|(raw<<8&65535),j=i*4;
    d[j]=Math.round((v>>11)*255/31);d[j+1]=Math.round((v>>5&63)*255/63);d[j+2]=Math.round((v&31)*255/31);d[j+3]=255;
  }
  for(const g of graphics)g.putImageData(pixels,0,0);
  frameCount++;
}
function state(s) {
  const previous=currentState;
  currentState=s;
  // Beat, pulse and event counters update diagnostics without rebuilding the map.
  if (s.every((v,i)=>v===previous[i]||[5,6,7,8,12,13,14,29,32,49].includes(i)))return;
  updateMap(s);
}
function status(s){$('#status').textContent=s;}
let paused=false;
const version=new URL(import.meta.url).search;
function audioLabel(){
  $('#start').textContent=paused?'Resume sound':ctx?.state==='running'?'Pause sound':'Enable sound';
}
function unlock(){
  if(ctx?.state==='suspended' && !paused)ctx.resume().catch(e=>status(e.message));
}
function bootDisplay(){
  let last=performance.now();
  function tick(now){
    if(!ready || paused || ctx.state==='running')return;
    if(now-last>=32){
      post({type:'app',part:'tala',op:'bootFrame',samples:Math.round(Math.min(now-last,80)*44.1)});
      last=now;
    }
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
}
async function start() {
  if(loading)return;
  if(ctx && ready){
    if(ctx.state==='running'){panic();await new Promise(r=>setTimeout(r,45));paused=true;await ctx.suspend();}
    else {paused=false;await ctx.resume();}
    audioLabel();$('#start').blur();
    return;
  }
  loading=true;$('#start').disabled=true;status('Loading instrument…');
  try{
    ctx=new AudioContext({sampleRate:44100,latencyHint:'interactive'});
    ctx.onstatechange=audioLabel;
    await ctx.audioWorklet.addModule('app_worklet.js'+version);
    await ctx.audioWorklet.addModule('worklet.js'+version);
    const response=await fetch('app.wasm'+version);if(!response.ok)throw Error(`Instrument download (${response.status})`);
    const wasm=await response.arrayBuffer();
    node=new AudioWorkletNode(ctx,'fm1',{numberOfInputs:0,numberOfOutputs:1,outputChannelCount:[2]});
    node.onprocessorerror=()=>{status('The audio engine stopped. Reload this page to start again.');ready=false;};
    const boot=new Promise((resolve,reject)=>{
      const timer=setTimeout(()=>reject(Error('Instrument did not start in time')),15000);
      node.port.onmessage=({data:m})=>{
        if(m.type==='ready'){clearTimeout(timer);ready=true;document.body.classList.add('ready');resolve();}
        if(m.type==='frame'){
          if(m.store)saves.frame(m.store);
          if(m.fb)framebuffer(m.fb);
          keyElements.forEach((e,i)=>e.classList.toggle('lit',!!(m.keys&(1<<i))));
          buttonElements.forEach((e,i)=>e.classList.toggle('lit',!!(m.buttons&(1<<i))));
        }
        if(m.type==='app'&&m.part==='tala'&&m.state)state(m.state);
      };
    });
    node.connect(ctx.destination);node.port.postMessage({type:'load',wasm,master,store:saves.load()},[wasm]);
    await boot;audioLabel();status('');
    state(initialState());
    for (const m of pending.splice(0)) post(m);
    if(ctx.state==='suspended')bootDisplay();
  }catch(e){status(`Could not start: ${e.message}`);node?.disconnect();await ctx?.close();ctx=null;node=null;ready=false;$('#start').textContent='Retry';}
  finally{loading=false;$('#start').disabled=false;}
}
function panic(){
  // Consume both halves of a physical chord, even if one finger stays down.
  // No delayed up can re-assert REC alone or restart playback.
  for(const bit of buttonOwners.keys())showButton(bit,false);
  buttonOwners.clear();buttonMask=0;
  buttonsPost(panicMask,true);
  for(const [key,group] of [...owners])for(const owner of [...group])noteOff(key,owner);
}
$('#start').addEventListener('click',start);
for(const name of ['pointerdown','pointerup','keydown','touchend']){
  document.addEventListener(name,e=>{if(!e.target.closest?.('#start'))unlock();},{capture:true,passive:true});
}
start();
$('#panic').addEventListener('click',panic);
$('#velocity').addEventListener('input',e=>$('output').value=e.target.value);
window.addEventListener('blur',panic);
document.addEventListener('visibilitychange',()=>{if(document.hidden)panic();});
const keyMap=new Map(codes.map((c,i)=>[c,i]));
document.addEventListener('keydown',e=>{
  if(e.code==='Escape'){
    if(!e.repeat)panic();
    return; // Also let the browser dismiss the enlarged screen.
  }
  if(e.ctrlKey||e.altKey||e.metaKey||['INPUT','SELECT','TEXTAREA'].includes(e.target.tagName))return;
  // Enter activates focused controls; Space always drives the transport.
  if(keyMap.has(e.code)){e.preventDefault();if(!e.repeat)noteOn(keyMap.get(e.code),'k'+e.code);}
  const bit=shortcuts.indexOf(e.code==='ShiftRight'?'ShiftLeft':e.code);
  if(bit<0)return;
  e.preventDefault();if(e.repeat)return;
  buttonOn(bit,e.code);
});
document.addEventListener('keyup',e=>{
  if(keyMap.has(e.code))noteOff(keyMap.get(e.code),'k'+e.code);
  const bit=shortcuts.indexOf(e.code==='ShiftRight'?'ShiftLeft':e.code);
  if(bit>=0)buttonOff(bit,e.code);
});
$('#screen-zoom').addEventListener('click',()=>$('#large-screen').showModal());
$('#close-screen').addEventListener('click',()=>$('#large-screen').close());
$('#large-screen').addEventListener('click',e=>{if(e.target===$('#large-screen'))$('#large-screen').close();});
const title=new Image();title.src='title.png';title.onload=()=>{if(!ready)for(const g of graphics)g.drawImage(title,0,0);};

async function connectMIDI(){
  try{
    if(!navigator.requestMIDIAccess)throw Error('Use Chrome or Edge for Web MIDI.');
    const midi=await navigator.requestMIDIAccess({sysex:false});
    $('#midi-settings').hidden=false;
    const refresh=()=>{
      const select=$('#midi-input'),last=select.value;
      select.replaceChildren(new Option('None',''));
      for(const input of midi.inputs.values())select.add(new Option(input.name,input.id));
      select.value=midi.inputs.has(last)?last:'';
      select.onchange=()=>{
        selectedMIDI?.removeEventListener('midimessage',receiveMIDI);selectedMIDI=null;panic();
        const input=midi.inputs.get(select.value);
        if(input){selectedMIDI=input;input.addEventListener('midimessage',receiveMIDI);}
      };
      if(selectedMIDI?.state==='disconnected'){panic();selectedMIDI=null;}
      $('#midi-status').textContent=midi.inputs.size?'Select an input. Messages enter the instrument’s USB MIDI port.':'No MIDI inputs found.';
    };
    refresh();midi.onstatechange=refresh;
  }catch(e){status(e.message);}
}
function receiveMIDI(e){if(!document.hidden)post({type:'app',part:'midi',data:Array.from(e.data)});}
$('#midi').addEventListener('click',connectMIDI);

// Read-only diagnostics for browser regression checks; no musical state setters.
window.talaDiagnostics=()=>({ready,audio:ctx?.state,sampleRate:ctx?.sampleRate,frames:frameCount,state:currentState.slice(),held:owners.size});
