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
  'KeyQ','Digit2','KeyW','Digit3','KeyE','Digit4','KeyR','KeyT','Digit6','KeyY','Digit7','KeyU','KeyI','Digit9','KeyO'];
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
function buttonOn(bit,owner) {
  if (paused) return;
  if (!buttonOwners.has(bit)) buttonOwners.set(bit,new Map());
  buttonOwners.get(bit).set(owner,performance.now());
  buttonMask |= 1<<bit;
  post({type:'buttons',mask:buttonMask});
  buttonElements[bit].classList.add('held');
  buttonElements[bit].setAttribute('aria-pressed','true');
}
function buttonOff(bit,owner) {
  const group=buttonOwners.get(bit), started=group?.get(owner);
  if (started === undefined) return;
  const release=()=>{
    if (group.get(owner)!==started) return;
    group.delete(owner);
    if (group.size) return;
    buttonOwners.delete(bit);buttonMask &= ~(1<<bit);
    post({type:'buttons',mask:buttonMask});
    buttonElements[bit].classList.remove('held');
    buttonElements[bit].setAttribute('aria-pressed','false');
  };
  // The host polls inputs at 16 ms. Fast clicks still need a real button edge.
  const delay=32-(performance.now()-started);
  if (delay>0) setTimeout(release,delay); else release();
}
function tap(bit) { const owner=Symbol();buttonOn(bit,owner);buttonOff(bit,owner); }
function holdable(g,down,up) {
  g.addEventListener('pointerdown',(e)=>{
    if (e.button!==0) return;
    e.preventDefault();g.setPointerCapture(e.pointerId);down(e.pointerId);
  });
  for (const event of ['pointerup','pointercancel','lostpointercapture'])
    g.addEventListener(event,(e)=>up(e.pointerId));
  g.addEventListener('keydown',(e)=>{if (['Enter',' '].includes(e.key)) {e.preventDefault();if(!e.repeat)down('focus');}});
  g.addEventListener('keyup',(e)=>{if(['Enter',' '].includes(e.key)){e.preventDefault();up('focus');}});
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
  el('circle',{cx:x+w-9,cy:y+9,r:1.9,class:'led'},g);
  buttonElements[bit]=g;holdable(g,(id)=>buttonOn(bit,id),(id)=>buttonOff(bit,id));
}
button(73,285,79,31,'OCT −',12,'Octave down');button(178,285,79,31,'OCT +',13,'Octave up');
const labels=['FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY','REC'];
const helps=['Effects rack','Context action','Hold to bend','Motion; hold for Expression','Scale group, interval or Compose lane','Clock source while stopped',
  'Return home or leave effects','Undo; hold for Sessions','Backing drone','Fill, or lane while Compose is stopped','Play or stop','Panic'];
for(let i=0;i<12;i++)button(608+(i%6)*64,181+Math.floor(i/6)*68,51,43,labels[i],i,helps[i]);
const shortcuts=['KeyA','KeyG','ShiftLeft','KeyL','KeyK','KeyP','Home','Backspace','BracketLeft','BracketRight','Space','Escape','Minus','Equal'];
const caps=['A','G','Shift','L','K','P','Home','Backspace','[',']','Space','Esc','−','='];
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
const overlays=['','Expression','Sessions','Favorites','Factory'];
function updateMap(s){
  const [mode,fx,page,running,fill,,,,,bend,clock,split,,,,lane,lost,overlay,slot,art,orn,depth,rate,glide,velocity]=s;
  let names=fx?[['Level','Decay','Tone','Type'],['Level','Time','Feedback','Type'],['Low','Mid','High','Frequency'],['Mix','Rate','Depth','Width'],['Mix','Rate','Depth','Feedback'],['Depth','Rate','Shape','Width']][page]:mode===1?['Sa','Latched keys','Backing','Pluck rate']:['Sa','Rhythm',clock?'External tempo':'Tempo','Drum level'];
  if(bend)names[0]='Bend range';
  let select=fx?'Effect page':'Playing mode',preset='Instrument',algo='Pitch collection',values=[];
  if(overlay===1){
    names=['Articulation','Glide','Depth','Rate'];
    values=[['Poly','Legato','Slide'][art],art===2?`${glide*10} ms`:'Slide only',depth,rate];
    if(bend){names[0]='Bend range';values[0]=`${bend/100} st`;}
    select='Ornament · '+['None','Andolan','Gamak','Vibrato'][orn];
    preset='Voice';algo='Velocity · '+['Normal','Soft','Firm','Fixed'][velocity];
  }else if(overlay>=2){
    names=overlay===2?['Name position','Letter','—','—']:['—','—','—','—'];
    select=['Slot','Pair','Patch'][overlay-2]+' '+(slot+1);
    preset=algo='—';
  }
  const context=names.map((n,i)=>n==='—'?'':`K${i+1} ${n}`).filter(Boolean);
  if(overlay>=2)context.unshift('SELECT '+select);
  $('#context').textContent=context.join('   ·   ');
  names.forEach((name,i)=>{knobHints[i].textContent=name;});
  $('#map-mode').textContent=overlays[overlay] || modes[mode]+(mode===3?(lane?' / Drums':' / Melody'):'')+(fx?' / '+fxNames[page]:'');
  mapRows('#knobs',[['MASTER','Output level'],['SELECT',select],['PRESET',preset],['ALGO',algo],...names.map((n,i)=>['K'+(i+1),values.length?`${n} · ${values[i]}`:n])]);
  const sel=lost?'Acknowledge clock loss':fx?'Toggle bypass':['No action','Clear latches',split?'Restore full keys':'Split tabla pads',lane?'No action':'Rest / tie held note','No action'][mode];
  const actions=[fx?'Close rack':'Open rack',sel,'Hold to bend · K1 range','Motion · hold Expression',
    mode===3?'Switch lanes':mode===1&&!fx?'Backing interval':'Next scale group',running?'Stop to change clock':'Clock source',
    fx?'Close rack':'Return to Riyaz','Undo · hold Sessions','Cycle backing',
    mode===3&&!running?'Switch lanes':fill?'Cancel fill':'Cue one-shot fill',clock?'Stop external playback':'Play / stop','Panic','Octave down','Octave up'];
  if(overlay)actions[6]='Exit '+overlays[overlay];
  if(overlay===1){
    for (const i of [0,1,4,5])actions[i]='—';
    actions[3]='Exit Expression';actions[7]='Hold for Sessions';
  }
  if(overlay>=2){
    for (const i of [0,2,3,5,8,9,10,12,13])actions[i]='—';
    if(running)actions[10]='Stop';
    actions[4]='Next: '+overlays[overlay===4?2:overlay+1];
    actions[1]=['Twice: recall slot','Recall pair','Twice: load patch'][overlay-2];
    actions[7]=['Twice: save slot','Pin scale / rhythm','—'][overlay-2];
  }
  const rows=actions.map((action,i)=>[labels[i]||['OCT −','OCT +'][i-12],action,caps[i]]);
  mapRows('#actions',[0,1,4,5,6,7,3].map(i=>rows[i]));
  mapRows('#performance',[10,9,8,2,12,13,11].map(i=>rows[i]));
}
const knobHints=Array.from({length:4},(_,i)=>text(642+i*106,158,'',svg,'panel-label assignment'));
updateMap(Array(25).fill(0));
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
  if ([0,1,2,3,4,9,10,11,15,16,17,18,19,20,21,22,23,24].every(i=>s[i]===previous[i]))return;
  const details=s[1]?`${fxNames[s[2]]} / SELECT page · SEL bypass`:`${modes[s[0]]} / ${s[4]?'FILL ARMED':s[3]?'PLAYING':'STOPPED'}`;
  $('#engine-status').lastChild.textContent=(overlays[s[17]] || details).toUpperCase();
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
    state(Array(25).fill(0));
    for (const m of pending.splice(0)) post(m);
    if(ctx.state==='suspended')bootDisplay();
  }catch(e){status(`Could not start: ${e.message}`);node?.disconnect();await ctx?.close();ctx=null;node=null;ready=false;$('#start').textContent='Retry';}
  finally{loading=false;$('#start').disabled=false;}
}
function releaseAll() {
  for(const [key,group] of [...owners])for(const owner of [...group])noteOff(key,owner);
  for(const [bit,group] of [...buttonOwners])for(const owner of [...group.keys()])buttonOff(bit,owner);
}
function panic(){releaseAll();tap(11);}
$('#start').addEventListener('click',start);
for(const name of ['pointerdown','pointerup','keydown','touchend']){
  document.addEventListener(name,e=>{if(!e.target.closest?.('#start'))unlock();},{capture:true,passive:true});
}
start();
$('#panic').addEventListener('click',panic);
$('#velocity').addEventListener('input',e=>$('output').value=e.target.value);
window.addEventListener('blur',()=>{if(ready)panic();});
document.addEventListener('visibilitychange',()=>{if(document.hidden&&ready)panic();});
const keyMap=new Map(codes.map((c,i)=>[c,i]));
document.addEventListener('keydown',e=>{
  if(e.ctrlKey||e.altKey||e.metaKey||['INPUT','SELECT','TEXTAREA'].includes(e.target.tagName))return;
  // Focused panel controls keep their own Space/Enter and arrows.
  if(['Space','Enter'].includes(e.code)&&e.target.closest('button,[role=button]'))return;
  if(keyMap.has(e.code)){e.preventDefault();if(!e.repeat)noteOn(keyMap.get(e.code),'k'+e.code);}
  const bit=shortcuts.indexOf(e.code==='ShiftRight'?'ShiftLeft':e.code);
  if(bit<0 || (bit===11 && $('#large-screen').open))return;
  e.preventDefault();if(e.repeat)return;
  if(bit===11)panic();else if([2,3,7].includes(bit))buttonOn(bit,e.code);else tap(bit);
});
document.addEventListener('keyup',e=>{
  if(keyMap.has(e.code))noteOff(keyMap.get(e.code),'k'+e.code);
  const bit=shortcuts.indexOf(e.code==='ShiftRight'?'ShiftLeft':e.code);
  if([2,3,7].includes(bit))buttonOff(bit,e.code);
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
