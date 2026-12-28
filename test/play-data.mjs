// SPDX-License-Identifier: MIT
// node --test test/play-data.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { runInNewContext } from 'node:vm';

const file = name => readFileSync(new URL('../play/' + name, import.meta.url), 'utf8');
const raw = JSON.parse(file('drives.json'));
const Drive = runInNewContext(file('data.js') + '\nDrive;');
Drive.init(raw);
const atSecond = (id, seconds) => Drive.at(id, seconds / Drive.info(id).duration);
const close = (a,b) => assert.ok(Math.abs(a-b) < 1e-9, a + ' ≠ ' + b);

test('Six trips have the fields offered in the phone editor, with no invented signals', () => {
  const ids = ['coast', 'climb', 'charge', 'sprint', 'summer', 'noise'];
  assert.deepEqual([...Drive.ids], ids);
  assert.deepEqual(Object.keys(raw.trips), ids);
  const ev = ['speed', 'outside', 'charge', 'temp', 'range', 'power'];
  const gas = ['speed', 'outside', 'rpm', 'fuel', 'water', 'oil', 'gear', 'noise'];
  ids.forEach((id, n) => {
    const info = Drive.info(id), expected = n < 3 ? ev : gas;
    assert.equal(info.kind, n < 3 ? 'ev' : 'gas');
    assert.ok(info.peak > 0 && info.peak < 1);
    assert.deepEqual([...info.fields].sort(), expected.slice().sort());
    for (const names of [info.title, info.description, Drive.phase(id,info.peak)]) {
      assert.equal(names.length,2);
      assert.ok(names.every(name=>typeof name === 'string' && name.trim().length > 0));
    }
    for (const field of info.fields) assert.ok(Object.hasOwn(raw.units, field));
    assert.deepEqual(Object.keys(Drive.at(id,0)), [...info.fields]);
    assert.deepEqual(Drive.at(id,-1), Drive.at(id,0));
    assert.deepEqual(Drive.at(id,5), Drive.at(id,1));
  });
});

for (const id of Drive.ids) {
  const {points, phases} = raw.trips[id];
  const {fields, duration} = Drive.info(id);
  test(id + ' reproduces every source reading, event boundary and distance integral', () => {
    let area = 0;
    const speed = fields.indexOf('speed') + 1;
    const cumulative = points.map((row,i) => {
      if (i) area += (row[0]-points[i-1][0]) * (row[speed]+points[i-1][speed]) / 2;
      return area;
    });
    assert.equal(area === 0, id === 'charge');
    points.forEach(([second, ...values],i) => {
      const t = second / duration;
      assert.deepEqual(Object.values(Drive.at(id,t)), values, id + ' at ' + second);
      close(Drive.distance(id,t), area ? cumulative[i]/area : 0);
    });
    for (const [s,ja,en] of phases) assert.deepEqual([...Drive.phase(id,s/duration)], [ja,en]);
    let previous = 0;
    for(let tick=0; tick<=2000; ++tick) {
      const t = tick/2000, values = Drive.at(id,t), position = Drive.distance(id,t);
      assert.ok(position >= previous && position <= 1);
      previous = position;
      assert.ok(Object.values(values).every(Number.isInteger));
      assert.ok(values.speed >= 0);
      if ('gear' in values) {
        assert.ok(values.gear >= 0 && values.gear <= 6);
        assert.ok([0,1].includes(values.noise));
        assert.ok(values.rpm > 0 && values.rpm < 8000);
      }
    }
  });
}

test('Road pauses at stops, even when the clock and temperatures keep moving', () => {
  for (const [id,a,b] of [['coast',95,141],['summer',830,1021],['noise',54,63]]) {
    const {duration} = Drive.info(id);
    close(Drive.distance(id,a/duration),Drive.distance(id,b/duration));
  }
  for(let i=0;i<=100;i++) {
    assert.equal(Drive.distance('charge',i/100),0);
    assert.equal(Drive.at('charge',i/100).speed,0);
  }
  // An initially stationary car gains 1/4 of this segment's distance by its midpoint.
  const run = 'sprint', d = s=>Drive.distance(run,s/Drive.info(run).duration);
  close(d(2.4)/d(2.8),.25);
});

test('The three EV stories match the demo and contrast discharge, heat and charging', () => {
  const coast = Drive.at('coast',0);
  assert.equal(coast.charge,72); assert.equal(coast.temp,34);
  assert.equal(Drive.at('climb',0).temp,34);
  assert.equal(Drive.at('climb',Drive.info('climb').peak).temp,43);
  assert.equal(Drive.at('charge',0).charge,32);
  assert.equal(Drive.at('charge',1).charge,72);
  assert.equal(Drive.at('charge',1).power,0);
  assert.ok(Drive.at('charge',.4).power > Drive.at('charge',.9).power);
});

test('Gears change discretely, revs fall on the upshift and the oil peak follows the coolant peak', () => {
  const a=atSecond('sprint',9.6), b=atSecond('sprint',10);
  assert.equal(a.gear,2); assert.equal(atSecond('sprint',9.99).gear,2); assert.equal(b.gear,3);
  assert.ok(b.speed>=a.speed && b.rpm<a.rpm);
  assert.equal(Drive.at('sprint',Drive.info('sprint').peak).gear,3);
  const start=Drive.at('summer',0), idle=atSecond('summer',916), pass=Drive.at('summer',Drive.info('summer').peak);
  assert.ok(idle.outside>start.outside);
  assert.ok(pass.oil>110 && pass.oil>idle.oil && pass.water<idle.water);
});

test('Two distinct rattle windows occur at similar speeds in different gears', () => {
  const trip = 'noise';
  for(const [a,b] of [[22,36],[71,86]]) {
    assert.equal(atSecond(trip,a-.001).noise,0); assert.equal(atSecond(trip,a).noise,1);
    assert.equal(atSecond(trip,b-.001).noise,1); assert.equal(atSecond(trip,b).noise,0);
  }
  const a=atSecond(trip,29), b=Drive.at(trip,Drive.info(trip).peak);
  assert.equal(b.noise,1); assert.ok(Math.abs(a.speed-b.speed)<=2);
  assert.notEqual(a.gear,b.gear); assert.ok(Math.abs(a.rpm-b.rpm)>1000);
});

test('An invalid dataset does not replace the previous drive', () => {
  assert.throws(()=>Drive.at('bogus',0),/Drive not loaded/);
  const copy=structuredClone(raw);
  copy.trips.summer.points[1][0]=0;
  assert.throws(()=>Drive.init(copy),/Invalid simulated drive/);
  assert.equal(Drive.at('summer',0).oil,84);
});
