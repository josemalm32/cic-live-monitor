import test from 'node:test';
import assert from 'node:assert/strict';
import { parseLogs, removePosition, sortFiles, exportName } from '../../web/analyzer/parser.js';

const H = 'time_ms,signal,value,unit,source,quality\n';
const one = (body, name = 'session-00000001.csv') => parseLogs([{ name, text: H + body }]);

test('old log: values, missing values and error rows', () => {
  const { trips, files } = one('18000,0,1236.65,rpm,1,1\n18000,34,,hPa,0,0\n19000,0,1300,rpm,1,1\n19000,34,,hPa,0,0\n'
    + '20000,error,NRC 31,2C01F30342010102,0,0\n');
  assert.equal(trips.length, 1);
  const t = trips[0];
  assert.deepEqual([...t.times], [0, 1]);
  assert.deepEqual([...t.series[0]], [1236.65, 1300]);
  assert.equal(t.series[34], undefined);
  assert.equal(t.hasPosition, false);
  assert.deepEqual(t.errors, [{ t: 2, reason: 'NRC 31', request: '2C01F30342010102' }]);
  assert.equal(t.duration, 2);
  assert.deepEqual(files[0], { name: 'session-00000001.csv', rows: 5, bad: 0, ok: true });
});

test('a block split between two files is one sample, whatever the order of opening', () => {
  const a = { name: 'session-00000009.csv', text: H + '1000,0,800,rpm,1,1\n2000,0,900,rpm,1,1\n' };
  const b = { name: 'session-00000010.csv', text: H + '2000,1,80,C,1,1\n3000,0,950,rpm,1,1\n' };
  for (const order of [[a, b], [b, a]]) {
    const { trips } = parseLogs(order);
    assert.equal(trips.length, 1);
    assert.deepEqual([...trips[0].times], [0, 1, 2]);
    assert.deepEqual([...trips[0].series[1]], [NaN, 80, NaN]);
    assert.deepEqual(trips[0].files, [a.name, b.name]);
  }
});

test('the clock going back starts a new trip', () => {
  const { trips } = one('90000,0,800,rpm,1,1\n91000,0,900,rpm,1,1\n15000,0,700,rpm,1,1\n');
  assert.equal(trips.length, 2);
  assert.equal(trips[1].startMs, 15000);
  assert.deepEqual([...trips[1].times], [0]);
});

test('position rows a few ms later belong to the same sample', () => {
  const { trips } = one('1000,0,800,rpm,1,1\n1040,lat,1.5,deg,2,1\n1040,lon,2.5,deg,2,1\n1040,speed,50,km/h,2,1\n'
    + '2000,0,900,rpm,1,1\n1990,lat,1.6,deg,2,1\n');
  const t = trips[0];
  assert.equal(trips.length, 1);
  assert.deepEqual([...t.times], [0, 1]);
  assert.deepEqual([...t.series.lat], [1.5, NaN]); // latitude without longitude is not a position
  assert.deepEqual([...t.series.speed], [50, NaN]);
  assert.equal(t.hasPosition, true);
});

test('0,0 and impossible positions are discarded', () => {
  const { trips } = one('1000,lat,0,deg,2,1\n1000,lon,0,deg,2,1\n2000,lat,95,deg,2,1\n2000,lon,1,deg,2,1\n');
  assert.equal(trips[0].hasPosition, false);
  assert.equal(trips[0].series.lat, undefined);
});

test('damaged rows are counted and ignored, CRLF and BOM accepted', () => {
  const { trips, files } = parseLogs([{ name: 'a.csv', text: '\ufeff' + (H + '1000,0,800,rpm,1,1\n1000,1,8x,C,1,1\n\0\0\0\n1000,2,9').replaceAll('\n', '\r\n') }]);
  assert.equal(files[0].bad, 3);
  assert.deepEqual(Object.keys(trips[0].series), ['0']);
});

test('a file with another header is refused', () => {
  const { trips, files } = parseLogs([{ name: 'x.csv', text: 'a,b\n1,2\n' }, { name: 'empty.csv', text: '' }]);
  assert.equal(trips.length, 0);
  assert.deepEqual(files.map((f) => f.ok), [false, false]);
});

test('unknown signals are kept with the unit of the file', () => {
  const { trips } = one('1000,36,5,V,1,1\n1000,heading,90,deg,2,1\n');
  assert.equal(trips[0].units[36], 'V');
  assert.equal(trips[0].series.heading[0], 90);
});

test('files are ordered by session number, others after them', () => {
  const names = ['b.csv', 'session-00000010.csv', 'session-00000009.csv', 'a.csv'].map((name) => ({ name }));
  assert.deepEqual(sortFiles(names).map((f) => f.name), ['session-00000009.csv', 'session-00000010.csv', 'a.csv', 'b.csv']);
});

test('the copy without position keeps only known rows', () => {
  const keep = '1000,0,800,rpm,1,1\n1000,34,,hPa,0,0\n1000,speed,50,km/h,2,1\n1500,error,no reply,2101,0,0\n';
  const drop = '1000,lat,1.5,deg,2,1\n1000,lon,2.5,deg,2,1\n1000,altitude,600,m,2,1\n1000,5,1001000,lat,1.5,deg,2,1\n1000,la';
  const out = removePosition([H + keep + drop, H + '2000,0,900,rpm,1,1\r\n']);
  assert.equal(out, H + keep + '2000,0,900,rpm,1,1\n');
  assert.equal(parseLogs([{ name: 'x', text: out }]).trips[0].hasPosition, false);
});

test('name of the exported file', () => {
  assert.equal(exportName(['session-00000007.csv']), 'session-00000007-no-position.csv');
  assert.equal(exportName(['session-00000007.csv', 'session-00000009.csv']), 'session-00000007-to-00000009-no-position.csv');
});
