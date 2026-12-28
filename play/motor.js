// SPDX-License-Identifier: MIT
// Simulated cabin sound. The first audio context is created by the sound button.
const Motor = (() => {
  'use strict';
  let current = null;
  const clamp = (x, max = 1) => Number.isFinite(x) ? Math.max(0, Math.min(max, x)) : 0;

  function build(ac) {
    const volume = (to, value = 0) => {
      const n = ac.createGain();
      n.gain.value = value; n.connect(to);
      return n;
    };
    const filter = (to, type, hz, q) => {
      const f = ac.createBiquadFilter();
      f.type = type; f.frequency.value = hz; f.Q.value = q; f.connect(to);
      return f;
    };
    const loop = seconds => {
      const s = ac.createBufferSource();
      s.buffer = ac.createBuffer(1, Math.round(ac.sampleRate * seconds), ac.sampleRate);
      s.loop = true;
      return s;
    };
    const master = volume(ac.destination);
    const cabin = filter(filter(master, 'lowpass', 2700, -2), 'highpass', 39, -2);
    const air = loop(3.73), hiss = air.buffer.getChannelData(0);
    for (let i = 0; i < hiss.length; i++) hiss[i] = Math.random() * 2 - 1;
    const road = volume(cabin), intake = volume(cabin);
    air.connect(filter(road, 'lowpass', 240, 0));
    air.connect(filter(road, 'bandpass', 720, 0.94));
    const throat = filter(intake, 'bandpass', 210, 1.7);
    air.connect(throat);

    // One cycle is two crank revolutions. Four slightly unequal firings give
    // a low idle rumble and the stronger, evenly spaced harmonics under load.
    const crank = ac.createOscillator(), real = new Float32Array(49), imag = new Float32Array(49);
    for (let n = 1; n < real.length; n++) {
      const rolloff = 1 / (1 + (n / 13) ** 1.7);
      [1, .85, .96, .77].forEach((strength, i) => {
        const phase = Math.PI * n * i / 2 + n * n * .007;
        real[n] += Math.cos(phase) * strength * rolloff;
        imag[n] += Math.sin(phase) * strength * rolloff;
      });
    }
    crank.setPeriodicWave(ac.createPeriodicWave(real, imag));
    const exhaust = volume(cabin), muffler = filter(exhaust, 'lowpass', 460, -2);
    crank.connect(muffler);
    // Different pressures on each firing, especially at idle.
    const flutter = volume(crank.detune);
    air.connect(filter(flutter, 'lowpass', 19, -2));
    const motor = ac.createOscillator(), whir = volume(cabin);
    motor.type = 'triangle'; motor.connect(whir);

    // A short damped mechanical rattle, gated only by the simulated noise flag.
    const knocks = loop(1.37), taps = knocks.buffer.getChannelData(0), rattle = volume(cabin);
    for (const onset of [0, .078, .21, .395, .46, .54, .804, .94, 1.02, 1.19, 1.26]) {
      const amp = .62 + Math.random() * .38;
      for (let k = 0; k < ac.sampleRate * .062; k++) {
        const t = k / ac.sampleRate, phase = 2 * Math.PI * t;
        const hit = .45 * Math.sin(phase * 544) + .26 * Math.sin(phase * 1287) + .55 * (Math.random() - .5);
        taps[Math.floor(onset * ac.sampleRate) + k] = hit * amp * Math.min(1, t * 900) * Math.exp(-t * 85);
      }
    }
    knocks.connect(rattle);
    for (const s of [air, crank, motor, knocks]) s.start();

    let prev;
    function update(r, kind) {
      const now = ac.currentTime, gas = kind === 'gas';
      const speed = clamp(r.speed, 240), rpm = gas ? clamp(r.rpm, 9000) : 0;
      const moving = clamp(speed / 90), revs = clamp(rpm / 5800);
      const continuous = prev && kind === prev.kind && now - prev.time < .4;
      const push = continuous ? clamp((speed - prev.speed) / (Math.max(.05, now - prev.time) * 19)) : 0;
      const shift = continuous && prev.gear !== r.gear;
      const load = shift ? .05 : .65 * revs + .35 * push;
      const set = (p, value, tau = .055) => {
        if (!prev && p !== master.gain) p.setValueAtTime(value, now);
        else p.setTargetAtTime(value, now, tau);
      };
      set(crank.frequency, Math.max(5, rpm / 120), .037);
      set(flutter.gain, 2200 - 1700 * revs);
      set(muffler.frequency, 295 + 610 * load);
      set(exhaust.gain, rpm ? .13 + .16 * load : 0, shift ? .015 : .06);
      set(throat.frequency, 175 + 320 * revs);
      set(intake.gain, rpm ? .12 + .42 * load : 0);
      set(motor.frequency, 95 + speed * 5);
      set(whir.gain, gas ? 0 : clamp(speed / 12) * (.012 + .019 * clamp(r.power / 65)));
      set(road.gain, .26 * Math.sqrt(moving), .09);
      set(knocks.playbackRate, .78 + .48 * moving);
      set(rattle.gain, gas && r.noise === 1 ? .245 : 0, .012);
      set(master.gain, .55, .012);
      prev = { kind, speed, gear: r.gear, time: now };
    }
    return { update, master };
  }

  function stop() {
    const s = current;
    if (!s) return;
    current = null;
    s.cancel?.();
    const close = () => { if (s.ac.state !== 'closed') s.ac.close().catch(() => {}); };
    if (!s.ready || s.ac.state !== 'running') return close();
    // Silence within one audio block or two, avoiding a click at cutoff.
    s.master.gain.setTargetAtTime(0, s.ac.currentTime, .002);
    setTimeout(close, 22);
  }

  async function start() {
    if (current?.ready && current.ac.state === 'running') return true;
    if (current && !current.ready) {
      const pending = current;
      return await pending.started && pending === current;
    }
    stop();
    const Audio = window.AudioContext || window.webkitAudioContext;
    if (!Audio) return false;
    let s, timer;
    try {
      s = current = { ac: new Audio() };
      // Keep resume() in the original tap. An interrupted browser can leave it
      // pending, so stop() and a timeout must both be able to end the attempt.
      const resumed = s.ac.resume();
      const cancelled = new Promise(resolve => {
        s.cancel = () => resolve(false);
        timer = setTimeout(s.cancel, 1800);
      });
      Object.assign(s, build(s.ac));
      s.started = Promise.race([resumed.then(() => s.ac.state === 'running', () => false), cancelled]);
      if (await s.started && current === s) return s.ready = true;
    } catch { /* Sound is optional. The drive keeps going without audio. */ }
    finally { clearTimeout(timer); }
    if (s && current === s) stop();
    return false;
  }
  return {
    start, stop,
    update(readings, kind) {
      if (this.active && readings && (kind === 'gas' || kind === 'ev')) current.update(readings, kind);
    },
    get active() { return !!current?.ready && current.ac.state === 'running'; }
  };
})();
