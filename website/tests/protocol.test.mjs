import test from 'node:test';
import assert from 'node:assert/strict';
import {parseStatus, matchesCommand} from '../protocol.mjs';

test('parses the real STM32 report and preserves zero', () => {
  assert.deepEqual(parseStatus('Mode=0 Button=RELEASED Light=4095/4095 ADC=0 LED=OFF\r\n'),
    {mode: 0, button: 'RELEASED', light: 4095, adc: 0, on: false});
  assert.equal(parseStatus('Mode=1 Button=PRESSED Light=0/4095 ADC=4095 LED=ON').light, 0);
});

test('handles sensor failure without inventing a reading', () => {
  assert.deepEqual(parseStatus('Mode=1 Button=PRESSED Light=ERR ADC=ERR LED=ON'),
    {mode: 1, button: 'PRESSED', light: null, adc: null, on: true});
});

test('rejects malformed and out-of-range telemetry', () => {
  for (const line of ['OK', 'UART bridge ready', 'Mode=2 Button=RELEASED Light=0/4095 ADC=0 LED=OFF',
    'Mode=0 Button=RELEASED Light=4096/4095 ADC=0 LED=OFF',
    'Mode=0 Button=RELEASED Light=0/4095 ADC=9999 LED=OFF',
    'Mode=0 Button=RELEASED Light=ERR ADC=0 LED=OFF',
    '<script>alert(1)</script>']) assert.equal(parseStatus(line), null);
});

test('manual power requires both the correct mode and reported light state', () => {
  assert.equal(matchesCommand('POWER 1', {mode: 0, on: true}), false);
  assert.equal(matchesCommand('POWER 1', {mode: 1, on: true}), true);
  assert.equal(matchesCommand('POWER 0', {mode: 1, on: false}), true);
  assert.equal(matchesCommand('MODE AUTO', {mode: 0}), true);
  assert.equal(matchesCommand('MODE MANUAL', {mode: 1}), true);
  assert.equal(matchesCommand('POWER 1', null), false);
  assert.equal(matchesCommand('invalid', {mode: 1}), false);
});
