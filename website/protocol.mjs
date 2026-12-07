export function parseStatus(line) {
  const match = /^Mode=([01]) Button=(PRESSED|RELEASED) Light=(\d{1,4}\/4095|ERR) ADC=(\d{1,4}|ERR) LED=(ON|OFF)(?: Brightness=(\d{1,3})(?: R=(\d{1,3}) G=(\d{1,3}) B=(\d{1,3}))?)?$/.exec(line.trim());
  if (!match) return null;
  const light = match[3] === 'ERR' ? null : Number(match[3].split('/')[0]);
  const adc = match[4] === 'ERR' ? null : Number(match[4]);
  const brightness = match[6] === undefined ? null : Number(match[6]);
  const color = match[7] === undefined ? null : {r: Number(match[7]), g: Number(match[8]), b: Number(match[9])};
  if (light > 4095 || adc > 4095 || brightness > 100 || (light === null) !== (adc === null)) return null;
  if (color && (color.r > 100 || color.g > 100 || color.b > 100 || color.r + color.g + color.b !== 100)) return null;
  return {mode: Number(match[1]), button: match[2], light, adc, on: match[5] === 'ON', brightness, color};
}

export function matchesCommand(command, state) {
  if (!state) return false;
  if (command === 'MODE AUTO') return state.mode === 0;
  if (command === 'MODE MANUAL') return state.mode === 1;
  if (command === 'POWER 0') return state.mode === 1 && !state.on;
  if (command === 'POWER 1') return state.mode === 1 && state.on;
  if (/^BRIGHTNESS (?:100|[0-9]{1,2})$/.test(command)) {
    const brightness = Number(command.slice(11));
    return state.mode === 1 && state.brightness === brightness && state.on === (brightness > 0);
  }
  const color = /^COLOR (100|[0-9]{1,2}) (100|[0-9]{1,2})$/.exec(command);
  if (color && state.color) {
    return state.color.r === Number(color[1]) && state.color.g === Number(color[2]) &&
      state.color.b === 100 - Number(color[1]) - Number(color[2]);
  }
  return false;
}

export function spectrumColor(x, y) {
  let r = Math.max(0, Math.min(1, x));
  let g = 1 - Math.max(0, Math.min(1, y));
  const total = Math.max(1, r + g);
  r = Math.round(r / total * 100);
  g = Math.min(100 - r, Math.round(g / total * 100));
  return {r, g, b: 100 - r - g};
}

export function previewColor({r, g, b}) {
  const peak = Math.max(r, g, b, 1);
  return `rgb(${Math.round(r / peak * 255)} ${Math.round(g / peak * 255)} ${Math.round(b / peak * 255)})`;
}
