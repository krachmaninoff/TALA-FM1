import './parts/parts_worklet.js';
import './parts/resample_worklet.js';
import './parts/midi_worklet.js';

function publishState(fm1) {
  fm1.part('tala', { state: Array.from({ length: 108 }, (_, i) => fm1.ex.web_value(i)) });
}
// Drain before each render quantum, independently of the 20 Hz UI snapshots.
function sendPackets(fm1) {
  for (let tag; (tag=fm1.ex.web_band_pop());) {
    const bytes=new Uint8Array(fm1.mem.buffer,fm1.ex.web_band_buffer(),tag&65535).slice();
    fm1.part('tala',{op:'packet',ip:tag>>>16,bytes},[bytes.buffer]);
  }
}
const SEL=1<<1;
function sharing(fm1){
  return fm1.ex.web_value(17)===12 && fm1.ex.web_value(67)===7;
}
// Space fast edges on the simulator clock, not a background-tab timer. This
// keeps a quick REC then PLAY distinct from a simultaneous panic chord.
function pollButtons(fm1) {
  if (!fm1.buttonEdges.length) return;
  const now=fm1.ex.web_now();
  if (((now-fm1.buttonTime)>>>0)<16) return;
  let mask=fm1.buttonEdges.shift();
  // Check the foreground selection here: the page can be one UI snapshot
  // behind a SELECT turn. Suppress the whole press until the user consents.
  if(!(mask&SEL))fm1.blockSel=false;
  else if(!(fm1.lastMask&SEL) && !fm1.blockSel && sharing(fm1)){
    fm1.blockSel=true;
    fm1.part('tala',{op:'confirmShare'});
  }
  if(fm1.blockSel)mask&=~SEL;
  fm1.lastMask=mask;
  fm1.ex.web_buttons(mask);
  fm1.buttonTime=now;
}
fm1Part({
  name: 'tala',
  load(fm1, rehearsal) {
    fm1.rehearsal=!!rehearsal;
    fm1.lastState=-1;
    fm1.buttonEdges=[];
    fm1.buttonTime=-16;
    fm1.lastMask=0;
  },
  message(fm1, m) {
    if (fm1.rehearsal && m.op==='packet' && (m.ip===0 || m.ip===1) &&
        m.bytes instanceof Uint8Array && m.bytes.length && m.bytes.length<=256) {
      new Uint8Array(fm1.mem.buffer,fm1.ex.web_band_buffer(),m.bytes.length).set(m.bytes);
      fm1.ex.web_band_receive(m.ip,m.bytes.length);
    }
    if (fm1.rehearsal && m.op==='action' && Number.isInteger(m.code)) fm1.ex.web_band_action(m.code);
    if (fm1.rehearsal && m.op==='shareTap' && sharing(fm1) && !fm1.lastMask && !fm1.buttonEdges.some(Boolean)){
      // The dialog may consume keyup. Deliver one complete physical SEL tap.
      fm1.ex.web_buttons(SEL);
      fm1.lastMask=SEL;
      fm1.buttonTime=fm1.ex.web_now();
      fm1.buttonEdges.splice(0,fm1.buttonEdges.length,0);
    }
    if (m.op==='buttons') {
      const edges=fm1.buttonEdges;
      if (m.panic) {
        edges.length=0;
        fm1.lastMask=m.mask;
        fm1.ex.web_buttons(m.mask);
        fm1.buttonTime=fm1.ex.web_now();
        edges.push(0);
      } else {
        if (edges.length===16) edges.pop(); // Always keep the latest release.
        edges.push(m.mask);
        pollButtons(fm1);
      }
    }
    // Before audio permission there are no process() calls. Drive the same
    // simulator silently from display ticks until the audio clock takes over.
    if (m.op === 'bootFrame' && !fm1.clockStarted) {
      for (let n=m.samples; n>0; n-=1024) {
        pollButtons(fm1);
        fm1.ex.web_render(Math.min(n,1024));
      }
      fm1.publish();
      publishState(fm1);
    }
    if (m.op === 'key') fm1.ex.web_key(m.key, m.velocity, 0);
  },
  process(fm1) {
    fm1.clockStarted=true;
    pollButtons(fm1);
    if (fm1.rehearsal) sendPackets(fm1);
    if (currentTime - fm1.lastState < 1 / 20) return;
    fm1.lastState = currentTime;
    publishState(fm1);
  }
});
