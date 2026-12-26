import './parts/parts_worklet.js';
import './parts/resample_worklet.js';
import './parts/midi_worklet.js';

let last = -1;
function publishState(fm1) {
  fm1.part('tala', { state: Array.from({ length: 25 }, (_, i) => fm1.ex.web_value(i)) });
}
fm1Part({
  name: 'tala',
  message(fm1, m) {
    // Before audio permission there are no process() calls. Drive the same
    // simulator silently from display ticks until the audio clock takes over.
    if (m.op === 'bootFrame' && !fm1.clockStarted) {
      for (let n=m.samples; n>0; n-=1024) fm1.ex.web_render(Math.min(n,1024));
      fm1.publish();
      publishState(fm1);
    }
    if (m.op === 'key') fm1.ex.web_key(m.key, m.velocity, 0);
  },
  process(fm1) {
    fm1.clockStarted=true;
    if (currentTime - last < 1 / 20) return;
    last = currentTime;
    publishState(fm1);
  }
});
