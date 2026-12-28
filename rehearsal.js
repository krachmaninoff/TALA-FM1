const frames=[...document.querySelectorAll('iframe')];
const enable=document.querySelector('#enable');
const instructions=document.querySelector('#instructions');
const players=frames.map(frame=>frame.contentWindow);
const keys=new Map();
let active=0, live=false;

// Only the two embedded simulators are endpoints. Identity comes from the
// sending window, never from a field in the datagram. A = 0, B = 1.
window.addEventListener('message',e=>{
  if(!live || e.origin!==location.origin)return;
  const i=players.indexOf(e.source), m=e.data;
  if(i<0 || m?.type!=='tala-packet' || m.ip!==1-i || !(m.bytes instanceof Uint8Array) ||
     !m.bytes.length || m.bytes.length>256)return;
  players[1-i].postMessage({type:'tala-packet',ip:i,bytes:m.bytes},location.origin,[m.bytes.buffer]);
});

function select(i){
  active=i;
  frames.forEach((frame,j)=>frame.parentElement.querySelector('.focus').setAttribute('aria-pressed',String(i===j)));
}
// A keyup can arrive in a different document from its keydown. Return it to
// the original instrument, even if a different player now has the keyboard.
function keyboard(doc){
  doc.addEventListener('keydown',e=>{
    if(!live)return;
    const owner=keys.get(e.code)??players[active].talaPlayer;
    owner.keyDown(e);
    if(e.defaultPrevented && !e.repeat && e.code!=='Enter')keys.set(e.code,owner);
  });
  doc.addEventListener('keyup',e=>{
    keys.get(e.code)?.keyUp(e);
    keys.delete(e.code);
  });
  doc.defaultView.addEventListener('blur',()=>{
    // Let focus settle before deciding that we lost the browser keyboard.
    setTimeout(()=>{
      if(document.hasFocus())return;
      for(const [code,owner] of keys)owner.keyUp({code});
      keys.clear();
    },0);
  });
}
keyboard(document);
document.addEventListener('visibilitychange',()=>{if(document.hidden)keys.clear();});

function describe(s){
  const role=s[50],members=s[52],ready=s[53];
  if(!role)return 'Solo';
  const who=role===1?'Host':'Guest';
  if(s[86]){
    const turn=s[94]===2?'Break':s[91]===255?'Together':s[91]!==s[51]?'Listen':s[51]?'Answer':'Your turn';
    return `${turn} · Cycle ${s[87]}${s[64]?' · Cue '+s[75]:''}`;
  }
  if(role===1 && s[68])return 'Guest waiting · Confirm on A';
  if(!(members&~1))return role===1?'Waiting for B':'Requesting a seat';
  return `${who} · ${ready&~1?'Ready to play':'Paired'}`;
}
function refresh(){
  const audio=players.map(p=>p.talaDiagnostics?.());
  live=audio.every(d=>d?.ready && d.audio==='running');
  frames.forEach((frame,i)=>{
    const panel=frame.parentElement;
    const d=audio[i];
    frame.inert=!live;
    panel.querySelector('fieldset').disabled=!live;
    const label=panel.querySelector('.link-state');
    const text=d?.ready?d.audio==='running'?describe(d.state):'Sound suspended':'Sound off';
    if(text!==label.textContent)label.textContent=text;
  });
  enable.disabled=live || !players.every(p=>p.talaPlayer);
  enable.textContent=live?'Both players on':'Enable both players';
}

frames.forEach((frame,i)=>{
  const panel=frame.parentElement, controls=panel.querySelector('fieldset');
  controls.append(document.querySelector('#shortcuts').content.cloneNode(true));
  panel.addEventListener('focusin',()=>select(i));
  panel.addEventListener('pointerdown',()=>select(i));
  panel.querySelector('.focus').addEventListener('click',()=>select(i));
  controls.addEventListener('click',e=>{
    const code=Number(e.target.dataset.action);
    if(live && code)players[i].postMessage({type:'tala-action',code},location.origin);
  });
  let resize;
  function bind(){
    const doc=frame.contentDocument;
    if(!doc || !players[i].talaPlayer)return;
    keyboard(doc);
    doc.addEventListener('pointerdown',()=>select(i),true);
    doc.addEventListener('focusin',()=>select(i));
    resize?.disconnect();
    resize=new ResizeObserver(()=>frame.style.height=Math.ceil(doc.body.getBoundingClientRect().height)+'px');
    resize.observe(doc.body);
    refresh();
  }
  frame.addEventListener('load',bind);
  if(frame.contentDocument?.readyState==='complete')bind();
});

enable.addEventListener('click',async()=>{
  enable.disabled=true;
  enable.textContent='Starting…';
  try{
    await Promise.all(players.map(p=>p.talaPlayer.start()));
    refresh();
    if(!live)throw Error('Check both instrument messages and retry.');
    instructions.textContent='Play a phrase on A, then answer on B. Click a player to direct the keyboard. Hold P for Stage · K next page · Home instrument · ] fill · Space + R panic and leave.';
    enable.blur();
  }catch(e){
    instructions.textContent=`Could not enable both players. ${e.message}`;
    refresh();
  }
});
setInterval(()=>{if(live)refresh();},200);
