#pragma once

static const char LOGIN_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="ru" data-theme="dark">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Вход — CRSF Bridge</title>
<style>
:root{--bg:#0f1115;--panel:#171a21;--text:#e6e8ee;--muted:#8b93a7;--border:#262b36;--accent:#4f8cff;--bad:#f85149;--input:#0c0e12}
[data-theme=light]{--bg:#eef1f6;--panel:#fff;--text:#151a22;--muted:#5d6677;--border:#d5dae4;--input:#fff}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;display:grid;place-items:center;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
form{width:min(340px,92vw);background:var(--panel);border:1px solid var(--border);border-radius:12px;padding:24px}
h1{font-size:17px;margin:0 0 4px}
p{margin:0 0 18px;color:var(--muted);font-size:13px}
label{display:block;font-size:13px;color:var(--muted);margin:12px 0 5px}
input{width:100%;padding:9px 10px;border-radius:8px;border:1px solid var(--border);background:var(--input);color:var(--text);font:inherit}
input:focus{outline:2px solid var(--accent);outline-offset:1px}
button{width:100%;margin-top:18px;padding:10px;border:0;border-radius:8px;background:var(--accent);color:#fff;font:600 15px inherit;cursor:pointer}
.err{margin-top:12px;color:var(--bad);font-size:13px}
</style>
</head>
<body>
<form method="post" action="/login">
<h1>CRSF Bridge</h1>
<p>Вход в панель управления</p>
<label for="u">Логин</label>
<input id="u" name="u" autocomplete="username" autofocus required>
<label for="p">Пароль</label>
<input id="p" name="p" type="password" autocomplete="current-password" required>
<button type="submit">Войти</button>
<div class="err" id="err"></div>
</form>
<script>
if(location.search.indexOf('err=1')>=0)document.getElementById('err').textContent='Неверный логин или пароль';
try{var t=localStorage.getItem('theme')||'dark';if(t==='auto')t=matchMedia('(prefers-color-scheme: light)').matches?'light':'dark';document.documentElement.dataset.theme=t;}catch(e){}
</script>
</body>
</html>
)HTML";

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="ru" data-theme="dark">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>CRSF Bridge</title>
<style>
:root{--bg:#0f1115;--panel:#171a21;--panel2:#1d2129;--text:#e6e8ee;--muted:#8b93a7;--border:#262b36;--accent:#4f8cff;--good:#3fb950;--warn:#d29922;--bad:#f85149;--input:#0c0e12;--c1:#4f8cff;--c2:#3fb950}
[data-theme=light]{--bg:#eef1f6;--panel:#fff;--panel2:#f5f7fb;--text:#151a22;--muted:#5d6677;--border:#d5dae4;--input:#fff;--c1:#2f6fe4;--c2:#1f9d4d}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{display:flex;flex-wrap:wrap;align-items:center;gap:10px;padding:12px 20px;border-bottom:1px solid var(--border);background:var(--panel)}
.brand{font-weight:700;margin-right:8px}
.tabs{display:flex;gap:4px;flex-wrap:wrap}
.tabs button{background:none;border:1px solid transparent;color:var(--muted);padding:7px 12px;border-radius:8px;font:inherit;cursor:pointer}
.tabs button.on{color:var(--text);border-color:var(--border);background:var(--panel2)}
.spacer{flex:1}
#logout{background:none;border:1px solid var(--border);color:var(--muted);padding:7px 12px;border-radius:8px;font:inherit;cursor:pointer}
#logout:hover{color:var(--text)}
main{display:none;max-width:980px;margin:0 auto;padding:20px}
main.on{display:block}
.grid{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));margin-bottom:12px}
.card{background:var(--panel);border:1px solid var(--border);border-radius:12px;padding:16px 18px;margin-bottom:12px}
.card h2{font-size:15px;margin:0 0 10px}
.card p{margin:0 0 10px}
.k{font-size:13px;color:var(--muted)}
.v{font-size:18px;font-weight:600;margin:2px 0;word-break:break-word}
.v.good{color:var(--good)} .v.warn{color:var(--warn)} .v.bad{color:var(--bad)}
.sub{font-size:13px;color:var(--muted)}
.cardhead{display:flex;flex-wrap:wrap;gap:8px;align-items:baseline;justify-content:space-between;margin-bottom:6px}
.legend{font-size:13px;color:var(--muted)}
.dot{display:inline-block;width:9px;height:9px;border-radius:50%;margin:0 4px 0 10px;vertical-align:middle}
.dot.c1{background:var(--c1)} .dot.c2{background:var(--c2)}
canvas{width:100%;height:220px;display:block}
table{width:100%;border-collapse:collapse;font-size:14px}
td{padding:5px 0;border-bottom:1px solid var(--border)}
td:last-child{text-align:right;font-variant-numeric:tabular-nums}
tr:last-child td{border-bottom:0}
.row{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(180px,1fr))}
label.f{display:flex;flex-direction:column;gap:5px;font-size:13px;color:var(--muted)}
input,select{padding:8px 10px;border-radius:8px;border:1px solid var(--border);background:var(--input);color:var(--text);font:inherit;width:100%}
input:focus,select:focus{outline:2px solid var(--accent);outline-offset:1px}
input:disabled,select:disabled{opacity:.5}
.actions{display:flex;flex-wrap:wrap;align-items:center;gap:12px;margin-top:14px}
button.btn{padding:9px 16px;border-radius:8px;border:1px solid var(--border);background:var(--panel2);color:var(--text);font:inherit;cursor:pointer}
button.btn.primary{background:var(--accent);border-color:var(--accent);color:#fff;font-weight:600}
button.btn.danger{border-color:var(--bad);color:var(--bad)}
button.btn:disabled{opacity:.5;cursor:default}
.msg{font-size:13px} .msg.ok{color:var(--good)} .msg.bad{color:var(--bad)}
.card.danger{border-color:color-mix(in srgb,var(--bad) 40%,var(--border))}
</style>
</head>
<body>
<header>
  <div class="brand" id="brand">CRSF Bridge</div>
  <nav class="tabs">
    <button data-v="v-home" class="on">Главная</button>
    <button data-v="v-link">Связь</button>
    <button data-v="v-settings">Настройки</button>
  </nav>
  <div class="spacer"></div>
  <button id="logout" type="button">Выйти</button>
</header>

<main id="v-home" class="on">
  <div class="grid">
    <div class="card"><div class="k">Ethernet</div><div class="v" id="st-eth">—</div><div class="sub" id="st-ethsub"></div></div>
    <div class="card"><div class="k">IP-адрес</div><div class="v" id="st-ip">—</div><div class="sub" id="st-ipsub"></div></div>
    <div class="card"><div class="k">Связь с платой</div><div class="v" id="st-conn">—</div><div class="sub" id="st-peer"></div></div>
    <div class="card"><div class="k">CRSF линия</div><div class="v" id="st-crsf">—</div><div class="sub" id="st-crsfsub"></div></div>
    <div class="card"><div class="k">Время работы</div><div class="v" id="st-uptime">—</div><div class="sub">Свободно памяти: <span id="st-heap">—</span></div></div>
  </div>

  <section class="card">
    <div class="cardhead">
      <h2>График соединения</h2>
      <div class="legend"><span class="dot c1"></span>Сеть RX <b id="lg-nrx">0</b><span class="dot c2"></span>Сеть TX <b id="lg-ntx">0</b></div>
    </div>
    <canvas id="chart" height="220"></canvas>
    <div class="sub">CRSF линия: RX <b id="lg-lrx">0</b> · TX <b id="lg-ltx">0</b> · окно 60 с</div>
  </section>

  <section class="card">
    <h2>Счётчики</h2>
    <table>
      <tr><td>Сеть RX</td><td id="c-nrx">—</td></tr>
      <tr><td>Сеть TX</td><td id="c-ntx">—</td></tr>
      <tr><td>CRSF RX</td><td id="c-lrx">—</td></tr>
      <tr><td>CRSF TX</td><td id="c-ltx">—</td></tr>
      <tr><td>Потери (очередь линии переполнена)</td><td id="c-drop">—</td></tr>
      <tr><td>Последние байты линии (hex)</td><td id="c-sniff">—</td></tr>
    </table>
  </section>
</main>

<main id="v-link">
  <section class="card">
    <h2>Связь между платами</h2>
    <p class="sub">Байты с CRSF-линии одной платы уходят по сети на вторую плату и наоборот.</p>
    <div class="row">
      <label class="f">Протокол
        <select id="l-proto"><option value="udp">UDP</option><option value="tcp">TCP</option></select>
      </label>
      <label class="f" id="l-role-wrap">Роль TCP
        <select id="l-role"><option value="server">Сервер (ждёт подключения)</option><option value="client">Клиент (подключается)</option></select>
      </label>
      <label class="f">Локальный порт
        <input id="l-local" type="number" min="1" max="65535">
      </label>
      <label class="f" id="l-pip-wrap">IP партнёра
        <input id="l-pip" placeholder="0.0.0.0" spellcheck="false">
      </label>
      <label class="f" id="l-pport-wrap">Порт партнёра
        <input id="l-pport" type="number" min="1" max="65535">
      </label>
    </div>
    <p class="sub" id="l-hint" style="margin-top:12px"></p>
    <div class="actions">
      <button id="l-apply" class="btn primary" type="button">Применить</button>
      <span id="l-msg" class="msg"></span>
    </div>
  </section>
  <section class="card">
    <h2>Как соединить две платы</h2>
    <p class="sub"><b>UDP, broadcast.</b> На обеих платах: протокол UDP, локальный порт 4210, IP партнёра пусто, порт партнёра 4210. Платы находят друг друга без указания адресов (одинаковая подсеть, один свитч).</p>
    <p class="sub"><b>UDP, напрямую.</b> На каждой плате укажите IP и порт второй платы (локальный порт может быть любым свободным).</p>
    <p class="sub"><b>TCP.</b> На первой плате: TCP, роль «Сервер», локальный порт 4210. На второй: TCP, роль «Клиент», IP партнёра — адрес первой платы, порт партнёра 4210.</p>
    <p class="sub">Состояние: <b id="l-state">—</b></p>
  </section>
</main>

<main id="v-settings">
  <section class="card">
    <h2>Сеть</h2>
    <div class="row">
      <label class="f">Режим
        <select id="n-mode"><option value="dhcp">Динамический (DHCP)</option><option value="static">Статический</option></select>
      </label>
      <label class="f">IP-адрес<input id="n-ip" placeholder="192.168.1.50" spellcheck="false"></label>
      <label class="f">Маска<input id="n-mask" placeholder="255.255.255.0" spellcheck="false"></label>
      <label class="f">Шлюз<input id="n-gw" placeholder="192.168.1.1" spellcheck="false"></label>
      <label class="f">MAC-адрес<input id="n-mac" placeholder="заводской" spellcheck="false"></label>
    </div>
    <p class="sub" style="margin-top:12px">MAC: пусто — заводской. Текущий MAC: <b id="n-maccur">—</b>. Изменения применяются после перезагрузки.</p>
    <div class="actions">
      <button id="n-apply" class="btn primary" type="button">Сохранить и перезагрузить</button>
      <span id="n-msg" class="msg"></span>
    </div>
  </section>

  <section class="card">
    <h2>Скорость линии CRSF</h2>
    <div class="row">
      <label class="f">Скорость
        <select id="b-baud">
          <option value="0">Авто (перебор)</option>
          <option value="115200">115200</option>
          <option value="400000">400000</option>
          <option value="921600">921600 (921K)</option>
        </select>
      </label>
      <label class="f">Полярность линии
        <select id="b-inv">
          <option value="0">Обычная (idle высокий)</option>
          <option value="1">Инвертированная (idle низкий, S.Port)</option>
          <option value="2">Авто (перебор полярности)</option>
        </select>
      </label>
    </div>
    <p class="sub" style="margin-top:12px">Скорость должна совпадать с EdgeTX (External RF → CRSF → Baud Rate). Авто: перебор 400000 → 921600 → 115200 раз в секунду, пока не пойдут кадры CRSF с верной CRC (как autobaud в ExpressLRS); на плате B в авто — 400000, модуль подстраивается сам. Полярность: у половины аппаратов и модулей линия CRSF инвертирована (в покое низкий уровень); «Авто» переключает инверсию при CRC-ошибках (как в ELRS), на A — после полного прохода по скоростям. Применяется сразу, без перезагрузки.</p>
    <div class="actions">
      <button id="b-apply" class="btn primary" type="button">Применить</button>
      <span id="b-msg" class="msg"></span>
    </div>
  </section>

  <section class="card">
    <h2>Пароль администратора</h2>
    <div class="row">
      <label class="f">Текущий пароль<input id="p-cur" type="password" autocomplete="current-password"></label>
      <label class="f">Новый пароль<input id="p-new" type="password" autocomplete="new-password"></label>
      <label class="f">Повторите новый<input id="p-new2" type="password" autocomplete="new-password"></label>
    </div>
    <div class="actions">
      <button id="p-apply" class="btn primary" type="button">Сменить пароль</button>
      <span id="p-msg" class="msg"></span>
    </div>
  </section>

  <section class="card">
    <h2>Оформление</h2>
    <div class="row">
      <label class="f">Тема
        <select id="t-theme"><option value="dark">Тёмная</option><option value="light">Светлая</option><option value="auto">Как в системе</option></select>
      </label>
    </div>
  </section>

  <section class="card danger">
    <h2>Сброс на заводские настройки</h2>
    <p class="sub">Пароль снова станет 1234, сеть — DHCP, связь — UDP 4210, MAC — заводской. Плата перезагрузится.</p>
    <div class="actions">
      <button id="f-reset" class="btn danger" type="button">Сбросить на заводские настройки</button>
      <span id="f-msg" class="msg"></span>
    </div>
  </section>
</main>

<script>
const $ = s => document.querySelector(s);
let last = null, S = {}, curTheme = 'dark';

function applyTheme(t) {
  curTheme = t;
  let m = t;
  if (t === 'auto') m = matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark';
  document.documentElement.dataset.theme = m;
  try { localStorage.setItem('theme', t); } catch (e) {}
}
matchMedia('(prefers-color-scheme: light)').addEventListener('change', () => { if (curTheme === 'auto') applyTheme('auto'); });
try { applyTheme(localStorage.getItem('theme') || 'dark'); } catch (e) {}

function show(id) {
  document.querySelectorAll('.view, main').forEach(v => v.classList.toggle('on', v.id === id));
  document.querySelectorAll('.tabs button').forEach(b => b.classList.toggle('on', b.dataset.v === id));
  if (id === 'v-home') drawChart();
}
document.querySelectorAll('.tabs button').forEach(b => b.onclick = () => show(b.dataset.v));

async function api(path, body) {
  const opt = body ? { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams(body) } : {};
  const r = await fetch(path, opt);
  if (r.status === 401) { location.href = '/login'; throw new Error('unauthorized'); }
  return r.json();
}
function msg(el, text, ok) { el.textContent = text; el.className = 'msg ' + (ok ? 'ok' : 'bad'); }
function fmtB(v) { v = v || 0; if (v >= 1048576) return (v / 1048576).toFixed(1) + ' МБ'; if (v >= 1024) return (v / 1024).toFixed(1) + ' КБ'; return Math.round(v) + ' Б'; }
function fmtRate(v) { return fmtB(v) + '/с'; }
function fmtTime(s) {
  const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60), ss = s % 60;
  return (d ? d + ' д ' : '') + h + ' ч ' + String(m).padStart(2, '0') + ' мин ' + String(ss).padStart(2, '0') + ' с';
}
function setText(id, t) { const e = document.getElementById(id); if (e) e.textContent = t; }

function drawChart() {
  if (!last) return;
  const c = $('#chart'); if (!c || !c.clientWidth) return;
  const H = 220, dpr = window.devicePixelRatio || 1, W = c.clientWidth;
  if (c.width !== Math.round(W * dpr) || c.height !== Math.round(H * dpr)) { c.width = Math.round(W * dpr); c.height = Math.round(H * dpr); }
  const g = c.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, W, H);
  const cs = getComputedStyle(document.documentElement);
  const c1 = cs.getPropertyValue('--c1').trim(), c2 = cs.getPropertyValue('--c2').trim();
  const grid = cs.getPropertyValue('--border').trim(), mut = cs.getPropertyValue('--muted').trim();
  const a = last.rateNetRx || [], b = last.rateNetTx || [], n = a.length;
  let max = 1024;
  for (let i = 0; i < n; i++) { if (a[i] > max) max = a[i]; if (b[i] > max) max = b[i]; }
  const mag = Math.pow(10, Math.floor(Math.log10(max)));
  max = Math.ceil(max / mag) * mag;
  const L = 64, R = 10, T = 10, B = 22, pw = W - L - R, ph = H - T - B;
  g.font = '11px system-ui, sans-serif'; g.textBaseline = 'middle'; g.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const y = T + ph - ph * i / 4;
    g.strokeStyle = grid; g.globalAlpha = .7; g.beginPath(); g.moveTo(L, y); g.lineTo(W - R, y); g.stroke(); g.globalAlpha = 1;
    g.fillStyle = mut; g.textAlign = 'right'; g.fillText(fmtB(max * i / 4) + '/с', L - 6, y);
  }
  g.textAlign = 'left'; g.fillText('−60 с', L, H - 8);
  g.textAlign = 'right'; g.fillText('сейчас', W - R, H - 8);
  const line = (arr, color) => {
    g.beginPath(); g.lineWidth = 2; g.strokeStyle = color; g.lineJoin = 'round';
    for (let i = 0; i < n; i++) {
      const x = L + (n < 2 ? 0 : i * pw / (n - 1)), y = T + ph - (arr[i] / max) * ph;
      i ? g.lineTo(x, y) : g.moveTo(x, y);
    }
    g.stroke();
  };
  line(b, c2); line(a, c1);
}
window.addEventListener('resize', drawChart);

const stateNames = { udp: 'UDP', listening: 'TCP: ждёт подключения', connecting: 'TCP: подключение…', connected: 'TCP: есть связь', idle: 'TCP: нет связи' };

function renderStatus(s) {
  last = s;
  setText('brand', 'CRSF Bridge · плата ' + s.board + (s.board === 'A' ? ' (пульт)' : ' (модуль)'));
  const eth = $('#st-eth');
  eth.textContent = s.ethLink ? 'Подключено' : 'Нет линка';
  eth.className = 'v ' + (s.ethLink ? 'good' : 'bad');
  setText('st-ethsub', s.ethLink ? s.linkSpeed + ' Мбит/с' : 'проверьте кабель');
  setText('st-ip', s.ip || '—');
  setText('st-ipsub', s.ip ? ('маска ' + s.mask + ' · шлюз ' + (s.gw && s.gw !== '0.0.0.0' ? s.gw : '—') + ' · ' + (s.ipMode === 'static' ? 'статика' : 'DHCP')) : (s.ethLink ? 'ожидание адреса…' : ''));
  const conn = $('#st-conn');
  conn.textContent = stateNames[s.state] || s.state;
  conn.className = 'v ' + (s.connected ? 'good' : 'warn');
  setText('st-peer', s.peerIp ? ('партнёр ' + s.peerIp + ':' + s.peerPort) : ('локальный порт ' + s.lp));
  setText('st-crsf', s.baud.toLocaleString('ru-RU') + ' бод');
  setText('st-crsfsub', 'GPIO ' + s.pin);
  setText('st-uptime', fmtTime(s.uptime));
  setText('st-heap', fmtB(s.freeHeap));
  const nr = s.rateNetRx[s.rateNetRx.length - 1] || 0, nt = s.rateNetTx[s.rateNetTx.length - 1] || 0;
  const lr = s.rateLineRx[s.rateLineRx.length - 1] || 0, lt = s.rateLineTx[s.rateLineTx.length - 1] || 0;
  setText('lg-nrx', fmtRate(nr)); setText('lg-ntx', fmtRate(nt));
  setText('lg-lrx', fmtRate(lr)); setText('lg-ltx', fmtRate(lt));
  setText('c-nrx', fmtB(s.netRx) + ' / ' + s.netRxPkts + ' порций');
  setText('c-ntx', fmtB(s.netTx) + ' / ' + s.netTxPkts + ' порций');
  setText('c-lrx', fmtB(s.lineRx));
  setText('c-ltx', fmtB(s.lineTx));
  setText('c-drop', fmtB(s.drops));
  setText('c-sniff', (s.sniff || '—') + ' · ' + Math.round(s.sniffAgeMs) + ' мс назад · idle ' + s.idleLevel);
  const st = stateNames[s.state] || s.state;
  setText('l-state', st + (s.connected ? ' · партнёр ' + s.peerIp + ':' + s.peerPort : ' · партнёра нет'));
  drawChart();
}

async function refreshStatus() {
  try { renderStatus(await api('/api/status')); } catch (e) {}
}

function toggleLink() {
  const tcp = $('#l-proto').value === 'tcp', role = $('#l-role').value;
  $('#l-role-wrap').style.display = tcp ? '' : 'none';
  const noPeer = tcp && role === 'server';
  $('#l-pip-wrap').style.display = noPeer ? 'none' : '';
  $('#l-pport-wrap').style.display = noPeer ? 'none' : '';
  $('#l-pport').disabled = noPeer;
  $('#l-hint').textContent = !tcp
    ? 'UDP: пустой IP партнёра — широковещательная отправка (broadcast) на порт партнёра; так платы находят друг друга без адресов. Для точечной отправки укажите IP второй платы.'
    : (role === 'server' ? 'TCP-сервер: ждёт подключения на локальном порту.' : 'TCP-клиент: подключается к IP и порту TCP-сервера (второй платы).');
}
$('#l-proto').onchange = toggleLink;
$('#l-role').onchange = toggleLink;

function fillSettings() {
  $('#n-mode').value = S.ipMode;
  $('#n-ip').value = S.ip || '';
  $('#n-mask').value = S.mask || '';
  $('#n-gw').value = S.gw || '';
  $('#n-mac').value = S.mac || '';
  $('#n-mac').placeholder = 'заводской (' + S.macFactory + ')';
  $('#n-maccur').textContent = S.macCurrent;
  $('#t-theme').value = S.theme;
  $('#b-baud').value = String(S.baud);
  $('#b-inv').value = String(S.invert);
  $('#l-proto').value = S.proto;
  $('#l-role').value = S.role;
  $('#l-local').value = S.lp;
  $('#l-pip').value = (S.peerIp && S.peerIp !== '0.0.0.0') ? S.peerIp : '';
  $('#l-pport').value = S.pp;
  toggleLink();
  const stat = S.ipMode === 'static';
  ['n-ip', 'n-mask', 'n-gw'].forEach(id => { document.getElementById(id).disabled = !stat; });
}
$('#n-mode').onchange = e => { const d = e.target.value !== 'static'; ['n-ip', 'n-mask', 'n-gw'].forEach(id => document.getElementById(id).disabled = d); };

$('#n-apply').onclick = async () => {
  const btn = $('#n-apply'), out = $('#n-msg');
  btn.disabled = true;
  try {
    const r = await api('/api/network', { mode: $('#n-mode').value, ip: $('#n-ip').value, mask: $('#n-mask').value, gw: $('#n-gw').value, mac: $('#n-mac').value });
    if (!r.ok) { msg(out, r.error || 'Ошибка', false); btn.disabled = false; return; }
    msg(out, 'Сохранено. Плата перезагружается — откройте панель по новому адресу.', true);
  } catch (e) { btn.disabled = false; }
};

$('#l-apply').onclick = async () => {
  const btn = $('#l-apply'), out = $('#l-msg');
  btn.disabled = true;
  try {
    const r = await api('/api/link', {
      proto: $('#l-proto').value, role: $('#l-role').value,
      localPort: $('#l-local').value, peerIp: $('#l-pip').value.trim() || '0.0.0.0', peerPort: $('#l-pport').value
    });
    msg(out, r.ok ? 'Применено' : (r.error || 'Ошибка'), !!r.ok);
  } catch (e) { msg(out, 'Нет ответа', false); }
  btn.disabled = false;
  refreshStatus();
};

$('#p-apply').onclick = async () => {
  const out = $('#p-msg'), cur = $('#p-cur'), nw = $('#p-new'), nw2 = $('#p-new2');
  if (nw.value !== nw2.value) { msg(out, 'Новые пароли не совпадают', false); return; }
  const r = await api('/api/password', { current: cur.value, 'new': nw.value });
  if (r.ok) { msg(out, 'Пароль изменён', true); cur.value = nw.value = nw2.value = ''; }
  else msg(out, r.error || 'Ошибка', false);
};

$('#b-apply').onclick = async () => {
  const out = $('#b-msg');
  const r = await api('/api/baud', { baud: $('#b-baud').value });
  const r2 = r.ok ? await api('/api/polarity', { invert: $('#b-inv').value }) : r;
  msg(out, r2.ok ? 'Применено' : (r2.error || 'Ошибка'), !!r2.ok);
  refreshStatus();
};

$('#t-theme').onchange = async e => {
  applyTheme(e.target.value);
  try { await api('/api/theme', { theme: e.target.value }); } catch (err) {}
  drawChart();
};

$('#f-reset').onclick = async () => {
  if (!confirm('Сбросить все настройки на заводские и перезагрузить плату?')) return;
  const out = $('#f-msg'), btn = $('#f-reset');
  btn.disabled = true;
  try {
    const r = await api('/api/factory-reset', {});
    if (!r.ok) { msg(out, r.error || 'Ошибка', false); btn.disabled = false; return; }
    msg(out, 'Сброшено. Плата перезагружается…', true);
    setTimeout(() => { location.href = '/login'; }, 10000);
  } catch (e) { btn.disabled = false; }
};

$('#logout').onclick = async () => { await fetch('/logout', { method: 'POST' }); location.href = '/login'; };

(async function init() {
  try {
    S = await api('/api/settings');
    applyTheme(S.theme);
    fillSettings();
  } catch (e) {}
  refreshStatus();
  setInterval(refreshStatus, 1000);
})();
</script>
</body>
</html>
)HTML";
