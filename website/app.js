import {parseStatus, matchesCommand} from './protocol.mjs';

const $ = id => document.getElementById(id);
const topic = '@msg/nightlight/';
const fields = ['client-id', 'token', 'secret'].map($);
let client = null;
let connected = false;
let connecting = false;
let state = null;
let receivedAt = 0;
let pending = null;

function showError(message = '') {
  $('page-error').textContent = message;
  $('page-error').hidden = !message;
}

function render() {
  document.body.classList.toggle('is-connected', connected);
  const fresh = connected && receivedAt > 0 && Date.now() - receivedAt < 5000;
  $('connection').textContent = connecting ? 'Connecting…' : connected ? 'NETPIE connected' : 'Not connected';
  $('freshness').textContent = fresh ? 'Live board report' : receivedAt ? 'Last known state · stale' : connected ? 'Waiting for board…' : 'Waiting for connection';
  $('connect-button').hidden = connected;
  $('connect-button').disabled = connecting;
  $('disconnect-button').hidden = !connected;
  fields.forEach(field => { field.disabled = connected || connecting; });
  $('auto').disabled = $('manual').disabled = !fresh || Boolean(pending);
  $('light-on').disabled = $('light-off').disabled = !fresh || state?.mode !== 1 || Boolean(pending);
  $('auto').setAttribute('aria-pressed', String(state?.mode === 0));
  $('manual').setAttribute('aria-pressed', String(state?.mode === 1));
  $('mode-help').textContent = !fresh ? 'Connect and wait for a live report to change modes.' :
    state.mode === 0 ? 'Auto uses room light to switch the LED. Choose Manual to use the buttons.' :
    'Manual lets you turn the red LED on or off. The physical button can change the mode too.';
  $('light-state').textContent = state ? state.on ? 'On' : 'Off' : 'Unknown';
  $('mode-state').textContent = state ? state.mode === 0 ? 'Auto' : 'Manual' : 'Unknown';
  $('button-state').textContent = state ? state.button === 'PRESSED' ? 'Pressed' : 'Released' : 'Unknown';
  $('last-report').textContent = receivedAt ? `${Math.floor((Date.now() - receivedAt) / 1000)}s ago` : 'No data yet';
  $('sensor-value').textContent = !state ? 'No reading' : state.light === null ? 'Sensor unavailable' : `${state.light} / 4095`;
  $('light-meter').hidden = !state || state.light === null;
  if (state && state.light !== null) $('light-meter').value = state.light;
}

function confirmCommand() {
  if (pending?.acknowledged && receivedAt >= pending.sentAt && matchesCommand(pending.command, state)) {
    $('command-message').textContent = `Board confirmed: ${pending.command}.`;
    pending = null;
  }
}

function onMessage(message) {
  if (message.destinationName === `${topic}status`) {
    const report = parseStatus(message.payloadString);
    if (!report) return;
    state = report;
    receivedAt = Date.now();
    confirmCommand();
  } else if (message.destinationName === `${topic}reply` && pending) {
    const reply = message.payloadString.trim();
    if (reply === 'OK') {
      pending.acknowledged = true;
      confirmCommand();
    } else if (reply.startsWith('ERR ')) {
      const errors = {
        'ERR MANUAL_REQUIRED': 'The board is in Auto. Choose Manual before changing the light.',
        'ERR STM32_OFFLINE': 'The ESP32 is online but is not receiving STM32 reports. Check the board connection.',
        'ERR STM32_TIMEOUT': 'The STM32 did not reply. Check the command wire from ESP32 to STM32.',
        'ERR BUSY': 'Another command is still running. Wait, then try again.',
        'ERR COMMAND': 'The board did not recognize the command.',
        'ERR LINE': 'The board received an incomplete or damaged command. Try again.'
      };
      showError(errors[reply] || 'The board rejected the command. Check its serial output.');
      $('command-message').textContent = 'Command not confirmed.';
      pending = null;
    }
  }
  render();
}

function connectionFailed(message) {
  connected = connecting = false;
  pending = null;
  $('command-message').textContent = 'Connect to receive live board reports.';
  showError(message);
  render();
}

$('connect-form').addEventListener('submit', event => {
  event.preventDefault();
  if (connected || connecting) return;
  if (!window.Paho?.Client) {
    showError('The MQTT library did not load. Restart the local server and reload this page.');
    return;
  }
  connecting = true;
  state = null;
  receivedAt = 0;
  showError();
  render();
  try {
    client = new window.Paho.Client('mqtt.netpie.io', 443, '/mqtt', $('client-id').value.trim());
    client.onMessageArrived = onMessage;
    client.onConnectionLost = response => {
      connectionFailed(response.errorCode ? 'NETPIE disconnected. Check internet access, then reconnect.' : '');
    };
    client.connect({
      useSSL: true,
      mqttVersion: 4,
      cleanSession: true,
      timeout: 15,
      userName: $('token').value.trim(),
      password: $('secret').value,
      onSuccess: () => {
        let subscriptions = 0;
        for (const name of ['status', 'reply']) {
          client.subscribe(topic + name, {
            qos: 0,
            timeout: 10,
            onSuccess: () => {
              subscriptions++;
              if (subscriptions === 2) {
                connected = true;
                connecting = false;
                render();
              }
            },
            onFailure: () => {
              if (client.isConnected()) client.disconnect();
              connectionFailed('NETPIE could not subscribe. Check the website device permissions and group.');
            }
          });
        }
      },
      onFailure: () => connectionFailed('Could not connect to NETPIE. Check the website device credentials and internet access.')
    });
  } catch {
    connectionFailed('Could not start the connection. Check the Client ID and reload this page.');
  }
});

$('disconnect-button').addEventListener('click', () => {
  if (client?.isConnected()) client.disconnect();
  connected = connecting = false;
  pending = null;
  $('command-message').textContent = 'Disconnected. No commands will be sent.';
  showError();
  render();
});

function sendCommand(command) {
  if (!connected || pending || !receivedAt || Date.now() - receivedAt >= 5000) return;
  if (command.startsWith('POWER') && state?.mode !== 1) return;
  showError();
  pending = {command, sentAt: Date.now(), acknowledged: false};
  try {
    const message = new window.Paho.Message(command);
    message.destinationName = `${topic}command`;
    message.qos = 0;
    message.retained = false;
    client.send(message);
    $('command-message').textContent = 'Command sent. Waiting for the board…';
  } catch {
    pending = null;
    showError('The command was not sent. Reconnect to NETPIE and try again.');
  }
  render();
}

for (const [id, command] of Object.entries({auto: 'MODE AUTO', manual: 'MODE MANUAL', 'light-on': 'POWER 1', 'light-off': 'POWER 0'})) {
  $(id).addEventListener('click', () => sendCommand(command));
}

setInterval(() => {
  if (pending && Date.now() - pending.sentAt >= 6500) {
    pending = null;
    $('command-message').textContent = 'Command not confirmed.';
    showError('No confirmation from the board. Check its connection before trying again.');
  }
  render();
}, 500);
render();

async function loadConfig() {
  try {
    const response = await fetch('config.json', {cache: 'no-store'});
    if (response.status === 404) return;
    if (!response.ok) throw new Error('config');
    const config = await response.json();
    for (const [id, key] of Object.entries({'client-id': 'clientId', token: 'token', secret: 'secret'})) {
      if (!$(id).value && typeof config[key] === 'string') $(id).value = config[key];
    }
  } catch {
    showError('Could not read config.json. Check its JSON format, or enter credentials in the form.');
  }
}
loadConfig();
