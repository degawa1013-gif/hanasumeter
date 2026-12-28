// SPDX-License-Identifier: MIT
// A single clock for the display, background, snapshots and exported animations.
// The public time t is a fraction of the whole trip. The source uses simulated seconds.
const Drive = (() => {
  const ids = Object.freeze(['coast', 'climb', 'charge', 'sprint', 'summer', 'noise']);
  let trips = new Map();

  function prepare(id, raw) {
    const { kind, title, description, peakAt, phases, points } = raw.trips[id];
    const [clock, ...fields] = raw.columns[kind];
    const speed = fields.indexOf('speed') + 1;
    const duration = points.at(-1)[0];
    const valid = rows => rows.length && rows[0][0] === 0 &&
      rows.every((row,i) => Number.isFinite(row[0]) && (!i || row[0] > rows[i-1][0]));
    if (clock !== 'seconds' || !speed || !(duration > 0) || !valid(points) || !valid(phases) ||
        !(peakAt >= 0 && peakAt <= duration) || phases.at(-1)[0] > duration ||
        points.some(row => row.length !== fields.length+1 || !row.every(Number.isFinite) || row[speed] < 0)) {
      throw new Error('Invalid simulated drive: ' + id);
    }
    const info = Object.freeze({ kind, title: Object.freeze(title.slice()), description: Object.freeze(description.slice()),
      duration, fields: Object.freeze(fields), peak: peakAt / duration });
    // Integrate piecewise-linear speed, not rounded display values. The common conversion
    // factor cancels when distance is divided by the length of the trip.
    const distance = [0];
    for (let i = 1; i < points.length; ++i) {
      const a = points[i-1], b = points[i];
      distance.push(distance[i-1] + (b[0]-a[0]) * (a[speed]+b[speed]) / 2);
    }
    return { info, points, phases: phases.map(([s, ja, en]) => [s, Object.freeze([ja, en])]), speed, distance };
  }

  function init(raw) {
    trips = new Map(ids.map(id => [id, prepare(id, raw)]));
  }
  function get(id) {
    const trip = trips.get(id);
    if (!trip) throw new RangeError('Drive not loaded: ' + id);
    return trip;
  }
  const seconds = (trip, t) => trip.info.duration * Math.max(0, Math.min(1, Number(t) || 0));
  // The tolerance prevents e.g. 57.99999999999999 from delaying a gear change by a frame.
  function index(rows, s) {
    let lo = 0, hi = rows.length;
    while (lo + 1 < hi) {
      const mid = (lo + hi) >> 1;
      if (rows[mid][0] <= s + 1e-9) lo = mid;
      else hi = mid;
    }
    return lo;
  }
  function at(id, t) {
    const trip = get(id), s = seconds(trip,t), i = index(trip.points,s);
    const a = trip.points[i], b = trip.points[i+1] || a;
    const mix = a === b ? 0 : Math.max(0, (s-a[0]) / (b[0]-a[0]));
    const result = {};
    trip.info.fields.forEach((key,j) => {
      const v = a[j+1];
      result[key] = key === 'gear' || key === 'noise' ? v : Math.round(v + (b[j+1]-v)*mix);
    });
    return result;
  }
  function phase(id, t) {
    const trip = get(id);
    return trip.phases[index(trip.phases, seconds(trip,t))][1];
  }
  function distance(id, t) {
    const trip = get(id), total = trip.distance.at(-1);
    if (!total) return 0;
    const s = seconds(trip,t), i = index(trip.points,s);
    const a = trip.points[i], b = trip.points[i+1];
    if (!b) return 1;
    const dt = Math.max(0, s-a[0]), v = a[trip.speed], dv = b[trip.speed]-v;
    const area = dt * (v + 0.5 * dv * dt / (b[0]-a[0]));
    return (trip.distance[i] + area) / total;
  }
  return Object.freeze({ ids, init, info: id => get(id).info, at, phase, distance });
})();
