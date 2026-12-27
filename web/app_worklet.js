import './parts/parts_worklet.js';
import './parts/resample_worklet.js';
import './parts/midi_worklet.js';

let last = -1;
function publishState(fm1) {
  fm1.part('tala', { state: Array.from({ length: 50 }, (_, i) => fm1.ex.web_value(i)) });
}
// Space fast edges on the simulator clock, not a background-tab timer. This
// keeps a quick REC then PLAY distinct from a simultaneous panic chord.
function pollButtons(fm1) {
  if (!fm1.buttonEdges.length) return;
  const now=fm1.ex.web_now();
  if (((now-fm1.buttonTime)>>>0)<16) return;
  fm1.ex.web_buttons(fm1.buttonEdges.shift());
  fm1.buttonTime=now;
}
fm1Part({
  name: 'tala',
  load(fm1) {
    fm1.buttonEdges=[];
    fm1.buttonTime=-16;
  },
  message(fm1, m) {
    if (m.op==='buttons') {
      const edges=fm1.buttonEdges;
      if (m.panic) {
        edges.length=0;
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
    if (currentTime - last < 1 / 20) return;
    last = currentTime;
    publishState(fm1);
  }
});
