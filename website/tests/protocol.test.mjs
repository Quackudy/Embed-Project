import test from 'node:test';
import assert from 'node:assert/strict';
import {parseStatus, matchesCommand, spectrumColor, previewColor} from '../protocol.mjs';

test('parses the real STM32 report and preserves zero', () => {
  assert.deepEqual(parseStatus('Mode=0 Button=RELEASED Light=4095/4095 ADC=0 LED=OFF\r\n'),
    {mode: 0, button: 'RELEASED', light: 4095, adc: 0, on: false, brightness: null, color: null});
  assert.equal(parseStatus('Mode=1 Button=PRESSED Light=0/4095 ADC=4095 LED=ON').light, 0);
});

test('handles sensor failure without inventing a reading', () => {
  assert.deepEqual(parseStatus('Mode=1 Button=PRESSED Light=ERR ADC=ERR LED=ON'),
    {mode: 1, button: 'PRESSED', light: null, adc: null, on: true, brightness: null, color: null});
});

test('rejects malformed and out-of-range telemetry', () => {
  for (const line of ['OK', 'UART bridge ready', 'Mode=2 Button=RELEASED Light=0/4095 ADC=0 LED=OFF',
    'Mode=0 Button=RELEASED Light=4096/4095 ADC=0 LED=OFF',
    'Mode=0 Button=RELEASED Light=0/4095 ADC=9999 LED=OFF',
    'Mode=0 Button=RELEASED Light=ERR ADC=0 LED=OFF',
    '<script>alert(1)</script>']) assert.equal(parseStatus(line), null);
});

test('manual power requires both the correct mode and reported light state', () => {
  assert.equal(matchesCommand('POWER 1', {mode: 0, on: true, brightness: null, color: null}), false);
  assert.equal(matchesCommand('POWER 1', {mode: 1, on: true, brightness: null, color: null}), true);
  assert.equal(matchesCommand('POWER 0', {mode: 1, on: false, brightness: null, color: null}), true);
  assert.equal(matchesCommand('MODE AUTO', {mode: 0}), true);
  assert.equal(matchesCommand('MODE MANUAL', {mode: 1}), true);
  assert.equal(matchesCommand('POWER 1', null), false);
  assert.equal(matchesCommand('invalid', {mode: 1}), false);
});


test('brightness reports and confirmations use the board value', () => {
  const state = parseStatus('Mode=1 Button=RELEASED Light=100/4095 ADC=3995 LED=ON Brightness=25');
  assert.equal(state.brightness, 25);
  assert.equal(matchesCommand('BRIGHTNESS 25', state), true);
  assert.equal(matchesCommand('BRIGHTNESS 50', state), false);
  assert.equal(matchesCommand('BRIGHTNESS 25', {...state, mode: 0}), false);
  assert.equal(matchesCommand('BRIGHTNESS 0', {...state, brightness: 0, on: false}), true);
  assert.equal(matchesCommand('BRIGHTNESS 101', {...state, brightness: 101}), false);
  assert.equal(parseStatus('Mode=1 Button=RELEASED Light=100/4095 ADC=3995 LED=ON Brightness=101'), null);
});


test('RGB ratios must sum to 100 and color confirmation preserves the board power state', () => {
  const state = parseStatus('Mode=1 Button=RELEASED Light=100/4095 ADC=3995 LED=OFF Brightness=25 R=25 G=50 B=25');
  assert.deepEqual(state.color, {r: 25, g: 50, b: 25});
  assert.equal(matchesCommand('COLOR 25 50', state), true);
  assert.equal(matchesCommand('COLOR 25 51', state), false);
  assert.equal(matchesCommand('COLOR 25 50', {...state, mode: 0}), true);
  for (const suffix of ['R=50 G=51 B=0', 'R=101 G=0 B=0', 'R=0 G=0 B=0', 'R=-1 G=50 B=51'])
    assert.equal(parseStatus(`Mode=1 Button=RELEASED Light=100/4095 ADC=3995 LED=ON Brightness=25 ${suffix}`), null);
});

test('spectrum reaches all three primaries and always preserves the ratio budget', () => {
  assert.deepEqual(spectrumColor(0, 1), {r: 0, g: 0, b: 100});
  assert.deepEqual(spectrumColor(1, 1), {r: 100, g: 0, b: 0});
  assert.deepEqual(spectrumColor(0, 0), {r: 0, g: 100, b: 0});
  for (const x of [-1, 0, .25, .333, .5, 1, 2]) {
    for (const y of [-1, 0, .25, .333, .5, 1, 2]) {
      const color = spectrumColor(x, y);
      assert.equal(color.r + color.g + color.b, 100);
      assert.ok(Object.values(color).every(n => Number.isInteger(n) && n >= 0 && n <= 100));
    }
  }
  assert.equal(previewColor({r: 25, g: 50, b: 25}), 'rgb(128 255 128)');
});
