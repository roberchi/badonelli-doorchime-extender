// The portal page: one static HTML file with all its script. It holds no settings or secrets
// itself: after the login it reads and writes everything through the JSON API (see portal.h).
#pragma once
#include <pgmspace.h>

static const char APP_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Intercom</title>
<style>
body{font:16px system-ui;margin:0;background:#eef1f4;color:#20242a}
main{max-width:560px;margin:auto;padding:16px 16px 96px}
h1{font-size:1.5rem}
details,.r{background:#fff;border:1px solid #ccd2d9;border-radius:10px;margin-bottom:12px;padding:12px 16px}
summary{font-weight:600;padding:4px 0;cursor:pointer}
label{display:block;margin:12px 0}label.k{display:flex;gap:10px}
input,select{width:100%;box-sizing:border-box;font:inherit;padding:9px;margin-top:4px}
input[type=checkbox]{width:22px}
small{display:block;color:#69717c}
button{font:inherit;border:1px solid #ccd2d9;background:#f6f8fa;color:#20242a;border-radius:8px;padding:10px 14px;margin:4px 6px 4px 0}
button:disabled{opacity:.5}
.p{background:#0969da;color:#fff;border-color:#0969da}
.e{border-color:#b42318;color:#b42318}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px}dd{margin:0;text-align:right}
.f{position:fixed;bottom:0;left:0;right:0;background:#fff;border-top:1px solid #ccd2d9;padding:12px;text-align:center}
.f button{width:100%;max-width:528px;margin:0}
#toast{position:fixed;left:12px;right:12px;bottom:76px;max-width:536px;margin:auto;padding:12px 16px;border-radius:10px;background:#20242a;color:#fff}
#toast.e{background:#b42318;color:#fff}
progress{width:100%}
[hidden]{display:none!important}
</style>
<main>
<h1>Intercom</h1>

<form id="login" class="r" hidden>
  <label>Portal password
    <input id="pw" type="password" autocomplete="current-password">
  </label>
  <button class="p">Log in</button>
  <div id="loginMsg"></div>
</form>

<div id="app" hidden>
  <div id="factory" class="r e" hidden>The factory portal password is still in use. Change it under Network.</div>
  <div class="r">
    <dl>
      <dt>Wi-Fi</dt><dd id="wifi">...</dd>
      <dt>Last ring</dt><dd id="last">-</dd>
      <dt>Microphone level</dt><dd id="level">-</dd>
      <dt>Purity</dt><dd id="purity">-</dd>
      <dt>Tone changes</dt><dd id="changes">-</dd>
      <dt>Connected PCs</dt><dd id="pcs">-</dd>
      <dt>Free memory</dt><dd id="memory">-</dd>
      <dt>iPhone notification</dt><dd id="pushover">-</dd>
      <dt>Webhook</dt><dd id="webhook">-</dd>
      <dt>Firmware</dt><dd id="version">-</dd>
    </dl>
    <button type="button" class="p" id="test">Test ring</button>
    <button type="button" id="restart">Restart</button>
    <button type="button" id="reset">Reset</button>
    <button type="button" id="logout">Log out</button>
  </div>
  <form id="cfg"></form>
  <details>
    <summary>Firmware update</summary>
    <p><small>Choose the .bin file of a release. The device restarts when it is done; settings are kept. Do not unplug it meanwhile.</small></p>
    <input type="file" id="fw" accept=".bin">
    <button type="button" id="upload">Upload and install</button>
    <progress id="prog" value="0" max="100" hidden></progress>
    <div id="upmsg"></div>
  </details>
  <div class="f"><button class="p" id="save">Save</button></div>
</div>
<div id="toast" hidden></div>
</main>
<script>
const $ = i => document.getElementById(i);
let token = localStorage.getItem('intercomToken') || '', timer = 0, toastTimer = 0, fields = [];

function toast(text, error) {
  const t = $('toast');
  t.textContent = text;
  t.className = error ? 'e' : '';
  t.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => t.hidden = true, 6000);
}

// Calls the JSON API. The token goes in a header (never in the address), and X-Intercom makes
// the request one that other websites cannot send from a browser.
async function api(path, options) {
  options = options || {};
  options.headers = Object.assign({'X-Intercom': '1'}, options.headers || {});
  if (token) options.headers.Authorization = 'Bearer ' + token;
  const r = await fetch('/api/' + path, options);
  if (r.status === 401) { showLogin(''); throw new Error('login required'); }
  return r;
}

function showLogin(message) {
  token = '';
  localStorage.removeItem('intercomToken');
  clearTimeout(timer);
  $('app').hidden = true;
  $('login').hidden = false;
  $('loginMsg').textContent = message;
  $('pw').value = '';
  $('pw').focus();
}

$('login').onsubmit = async e => {
  e.preventDefault();
  $('loginMsg').textContent = '';
  try {
    const r = await fetch('/api/login', {method: 'POST', headers: {'X-Intercom': '1'},
                                          body: new URLSearchParams({password: $('pw').value})});
    const d = await r.json();
    if (!r.ok) { $('loginMsg').textContent = d.error; return; }
    token = d.token;
    localStorage.setItem('intercomToken', token);
    start();
  } catch (x) { $('loginMsg').textContent = 'Device unreachable'; }
};

// Builds the settings form from the field list sent by the device.
function build(list, openFirst) {
  const form = $('cfg');
  form.textContent = '';
  fields = list;
  let box = null, sections = 0;
  list.forEach(f => {
    if (f.t === 'section') {
      box = document.createElement('details');
      box.open = openFirst && sections++ === 0;
      const s = document.createElement('summary');
      s.textContent = f.n;
      box.append(s);
      form.append(box);
      return;
    }
    const label = document.createElement('label');
    let input;
    if (f.t === 'bool') {
      label.className = 'k';
      input = document.createElement('input');
      input.type = 'checkbox';
      input.checked = f.v;
      const text = document.createElement('span');
      text.textContent = f.n;
      if (f.h) { const h = document.createElement('small'); h.textContent = f.h; text.append(h); }
      label.append(input, text);
    } else {
      label.append(document.createTextNode(f.n));
      if (f.t === 'choice') {
        input = document.createElement('select');
        f.o.forEach(o => {
          const option = document.createElement('option');
          option.value = o[0];
          option.textContent = o[1];
          input.append(option);
        });
        input.value = String(f.v);
      } else {
        input = document.createElement('input');
        if (f.t === 'secret') {
          input.type = 'password';
          input.autocomplete = 'new-password';
          input.maxLength = f.len;
          input.placeholder = f.set ? 'Saved: leave blank to keep' : 'Not set';
        } else if (f.t === 'int' || f.t === 'dec') {
          input.type = 'number';
          input.min = f.min;
          input.max = f.max;
          input.step = f.t === 'int' ? '1' : 'any';
          input.value = f.v;
        } else {
          input.setAttribute('autocapitalize', 'off');
          input.setAttribute('autocorrect', 'off');
          input.maxLength = f.len;
          input.value = f.v;
        }
      }
      label.append(input);
      if (f.h) { const h = document.createElement('small'); h.textContent = f.h; label.append(h); }
    }
    f.el = input;
    box.append(label);
  });
}

// What is sent when saving: unchecked boxes are left out, empty secrets mean "keep".
function collect() {
  const p = new URLSearchParams();
  fields.forEach(f => {
    if (f.t === 'section') return;
    if (f.t === 'bool') { if (f.el.checked) p.append(f.id, '1'); }
    else if (f.t === 'secret') { if (f.el.value) p.append(f.id, f.el.value); }
    else p.append(f.id, f.el.value);
  });
  return p;
}

// Saves with a REST call and stays on the page, so a refresh cannot send the form again.
$('save').onclick = async () => {
  const button = $('save');
  button.disabled = true;
  try {
    const r = await api('save', {method: 'POST', body: collect()});
    const d = await r.json();
    toast(d.ok ? d.message : d.error, !d.ok);
    if (d.ok) {
      fields.forEach(f => {
        if (f.t === 'secret' && f.el.value) { f.el.value = ''; f.el.placeholder = 'Saved: leave blank to keep'; }
      });
    }
  } catch (e) { if (e.message !== 'login required') toast('Error: ' + e.message, true); }
  button.disabled = false;
};

async function action(path, question) {
  if (question && !confirm(question)) return;
  try {
    const r = await api(path, {method: 'POST'});
    toast(await r.text(), !r.ok);
  } catch (e) { if (e.message !== 'login required') toast('Error: ' + e.message, true); }
}
$('test').onclick = () => action('test');
$('restart').onclick = () => action('restart');
$('reset').onclick = () => action('reset', 'Erase all settings?');
$('logout').onclick = async () => {
  try { await api('logout', {method: 'POST'}); } catch (e) {}
  showLogin('');
};

$('upload').onclick = () => {
  const file = $('fw').files[0];
  if (!file) { toast('Choose a .bin file first', true); return; }
  const x = new XMLHttpRequest();
  x.open('POST', '/api/update');
  x.setRequestHeader('X-Intercom', '1');
  if (token) x.setRequestHeader('Authorization', 'Bearer ' + token);
  x.upload.onprogress = e => { $('prog').hidden = false; $('prog').value = e.loaded * 100 / e.total; };
  x.onload = () => {
    if (x.status === 401) { showLogin('Log in to update the firmware.'); return; }
    let d = {};
    try { d = JSON.parse(x.responseText); } catch (e) {}
    $('upmsg').textContent = d.message || d.error || ('Error ' + x.status);
  };
  x.onerror = () => { $('upmsg').textContent = 'Upload failed'; };
  const body = new FormData();
  body.append('firmware', file);
  x.send(body);
};

async function poll() {
  try {
    const s = await (await api('status')).json();
    $('wifi').textContent = s.wifi;
    $('last').textContent = s.last < 0 ? 'none' : s.last + ' s ago';
    $('level').textContent = s.level.toFixed(4);
    $('purity').textContent = s.purity.toFixed(2);
    $('changes').textContent = s.changes;
    $('pcs').textContent = s.pcs;
    $('memory').textContent = Math.round(s.memory / 1024) + ' kB';
    $('pushover').textContent = s.pushover;
    $('webhook').textContent = s.webhook;
  } catch (e) {
    if (e.message === 'login required') return;
    $('wifi').textContent = 'device unreachable';
  }
  timer = setTimeout(poll, 1000);
}

async function start() {
  clearTimeout(timer);
  try {
    const d = await (await api('form')).json();
    $('version').textContent = d.version;
    $('factory').hidden = !d.factoryPassword;
    build(d.fields, d.openFirst);
    $('login').hidden = true;
    $('app').hidden = false;
    poll();
  } catch (e) {
    if (e.message === 'login required') return;
    $('login').hidden = false;
    $('loginMsg').textContent = 'Device unreachable';
  }
}
start();
</script>
</html>)HTML";
