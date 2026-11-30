export function parseStatus(line) {
  const match = /^Mode=([01]) Button=(PRESSED|RELEASED) Light=(\d{1,4}\/4095|ERR) ADC=(\d{1,4}|ERR) LED=(ON|OFF)$/.exec(line.trim());
  if (!match) return null;
  const light = match[3] === 'ERR' ? null : Number(match[3].split('/')[0]);
  const adc = match[4] === 'ERR' ? null : Number(match[4]);
  if (light > 4095 || adc > 4095 || (light === null) !== (adc === null)) return null;
  return {mode: Number(match[1]), button: match[2], light, adc, on: match[5] === 'ON'};
}

export function matchesCommand(command, state) {
  if (!state) return false;
  if (command === 'MODE AUTO') return state.mode === 0;
  if (command === 'MODE MANUAL') return state.mode === 1;
  if (command === 'POWER 0') return state.mode === 1 && !state.on;
  if (command === 'POWER 1') return state.mode === 1 && state.on;
  return false;
}
