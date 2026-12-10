// EVE dashboard: talks to the Main board over Web Serial (115200 baud) or over WiFi (WebSocket, port 81, same
// lines as the serial port; firmware/main/src/console.cpp) and flashes boards with esptool-js.
// Serial protocol (firmware/main/src/main.cpp): single letters are commands, "{...}" goes to Vision,
// other lines are messages to EVE. Dashboard lines start with "#" and are answered with "@tag {json}".
// Runs from GitHub Pages or from the local helper (tools/dashboard_server.py, START_DASHBOARD.bat), which
// adds building on this PC and this PC's address.
import { ESPLoader, Transport } from "./vendor/esptool-js-0.7.0.js";

const $ = (id) => document.getElementById(id);
const BAUD = 115200;
const DASHBOARD_VERSION = "0.8.0";  // bump when the dashboard changes
$("dashVer").textContent = "Dashboard v" + DASHBOARD_VERSION;

// ---------------------------------------------------------------- theme and navigation
const THEME_KEY = "eve-theme";
try { const t = localStorage.getItem(THEME_KEY); if (t) document.documentElement.dataset.theme = t; } catch {}
$("btnTheme").onclick = () => {
  const dark = document.documentElement.dataset.theme
    ? document.documentElement.dataset.theme === "dark"
    : matchMedia("(prefers-color-scheme: dark)").matches;
  document.documentElement.dataset.theme = dark ? "light" : "dark";
  try { localStorage.setItem(THEME_KEY, document.documentElement.dataset.theme); } catch {}
};
for (const b of document.querySelectorAll("#nav button")) {
  b.onclick = () => {
    document.querySelectorAll("#nav button").forEach((x) => x.classList.toggle("on", x === b));
    document.querySelectorAll(".page").forEach((p) => p.classList.toggle("on", p.id === "page-" + b.dataset.page));
    if (b.dataset.page === "wifi" && linked()) { send("#net"); send("#openai"); }
    if (b.dataset.page === "profile" && linked()) { send("#name"); send("#profile"); }
    if (b.dataset.page === "profile") { memLoad(); turnLoad(); }
    if ((b.dataset.page === "faces") !== faces.open) facesOpen(b.dataset.page === "faces");
  };
}

// ---------------------------------------------------------------- helpers
const esc = (s) => String(s ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
const now = () => new Date().toLocaleTimeString();
function pill(id, cls, text) {
  const p = $(id);
  p.classList.remove("ok", "bad", "warn");
  if (cls) p.classList.add(cls);
  $(id + "Tx").textContent = text;
}
function event(text) {
  const el = $("events");
  el.textContent = `${now()}  ${text}\n` + el.textContent.slice(0, 6000);
}
function fmtUptime(s) {
  if (s == null) return "–";
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60);
  return h ? `${h} h ${m} m` : m ? `${m} m ${s % 60} s` : `${s} s`;
}

// ---------------------------------------------------------------- serial link
const serial = { port: null, reader: null, writer: null, loop: null, buf: "", closing: false, timers: [] };
const net = { ws: null, buf: "" };  // the same link over WiFi
const linked = () => !!(serial.writer || (net.ws && net.ws.readyState === WebSocket.OPEN));
const consoleLines = [];

function consoleAdd(text, cls = "") {
  const dashboardLine = /^(@|#)/.test(text) || (cls === "tx" && /^#/.test(text));
  consoleLines.push(`[${now()}] ${cls === "tx" ? "> " : ""}${text}`);
  if (consoleLines.length > 5000) consoleLines.shift();
  if (dashboardLine && !$("showJson").checked) return;
  const c = $("console");
  const span = document.createElement("span");
  if (cls) span.className = cls;
  span.textContent = (cls === "tx" ? "> " : "") + text + "\n";
  c.appendChild(span);
  while (c.childNodes.length > 3000) c.removeChild(c.firstChild);
  if ($("autoScroll").checked) c.scrollTop = c.scrollHeight;
}

// shown: what the console shows instead of the line (e.g. without a password).
async function send(line, shown = line) {
  if (!linked()) return false;
  consoleAdd(shown, "tx");
  if (serial.writer) await serial.writer.write(new TextEncoder().encode(line + "\n"));
  else net.ws.send(line + "\n");
  return true;
}

async function connect() {
  if (!("serial" in navigator)) { $("noSerial").hidden = false; return; }
  try {
    const port = await navigator.serial.requestPort();
    await openPort(port);
  } catch (e) {
    if (e.name !== "NotFoundError") event("connect failed: " + e.message);
  }
}

async function openPort(port) {
  if (net.ws) wsDisconnect();
  await port.open({ baudRate: BAUD });
  serial.port = port;
  serial.writer = port.writable.getWriter();
  serial.closing = false;
  setLink("usb", true);
  pill("pLink", "ok", "connected");
  consoleAdd("serial port open", "sys");
  serial.loop = readLoop();
  startPolling();
}

// After USB or WiFi connects: poll status and sensors.
function startPolling() {
  serial.timers.push(setInterval(() => send("#status"), 3000));
  serial.timers.push(setInterval(() => send("#sensors"), 1000));  // Monitor tiles
  setTimeout(() => { send("#status"); send("#net"); }, 300);
  // Firmware from before the dashboard treats "#status" as a message to EVE and never answers.
  state.status = null;
  state.vision.online = false;
  setTimeout(() => { if (linked() && !state.status) $("oldFw").hidden = false; }, 8000);
}

async function readLoop() {
  const decoder = new TextDecoder();
  while (serial.port && serial.port.readable && !serial.closing) {
    serial.reader = serial.port.readable.getReader();
    try {
      for (;;) {
        const { value, done } = await serial.reader.read();
        if (done) break;
        serial.buf = splitLines(serial.buf + decoder.decode(value, { stream: true }), handleLine);
      }
    } catch (e) {
      if (!serial.closing) consoleAdd("read error: " + e.message, "err");
    } finally {
      serial.reader.releaseLock();
      serial.reader = null;
    }
    if (!serial.closing) break;  // device lost
  }
  if (!serial.closing) await disconnect(true, true);
}

async function disconnect(lost = false, fromLoop = false) {
  if (!serial.port) return null;
  serial.closing = true;
  serial.timers.forEach(clearInterval);
  serial.timers = [];
  try { if (serial.reader) await serial.reader.cancel(); } catch {}
  if (!fromLoop) { try { await serial.loop; } catch {} }
  try { if (serial.writer) { serial.writer.releaseLock(); } } catch {}
  serial.writer = null;
  const port = serial.port;
  serial.port = null;
  try { if (port) await port.close(); } catch {}
  setLink("usb", false);
  pill("pLink", lost ? "bad" : "", lost ? "disconnected" : "not connected");
  consoleAdd(lost ? "serial port lost (unplugged?)" : "serial port closed", "sys");
  return port;
}

// One Connect button; the dropdown in the pill picks USB or WiFi, and is locked while connected.
const LINK_KEY = "eve-link";
function setLink(kind, connected) {
  $("linkSel").value = kind;
  $("linkSel").disabled = connected;
  $("wsAddr").hidden = kind !== "wifi";
  $("btnConnect").textContent = connected ? "Disconnect" : "Connect";
}
try { setLink(localStorage.getItem(LINK_KEY) === "wifi" ? "wifi" : "usb", false); } catch { setLink("usb", false); }
$("linkSel").onchange = () => {
  setLink($("linkSel").value, false);
  try { localStorage.setItem(LINK_KEY, $("linkSel").value); } catch {}
};
$("btnConnect").onclick = () => {
  if (serial.port) return disconnect();
  if (net.ws) return wsDisconnect();
  return $("linkSel").value === "wifi" ? wsConnect() : connect();
};

// Whole lines out of buf go to onLine; returns the unfinished rest.
function splitLines(buf, onLine) {
  let i;
  while ((i = buf.search(/\r?\n/)) >= 0) {
    const line = buf.slice(0, i).replace(/\r$/, "");
    buf = buf.slice(buf[i] === "\r" ? i + 2 : i + 1);
    if (line.length) onLine(line);
  }
  return buf;
}

// ---------------------------------------------------------------- WiFi link
const WS_KEY = "eve-ws-addr";
try { $("wsAddr").value = localStorage.getItem(WS_KEY) || ""; } catch {}

async function wsConnect() {
  // A page from https (GitHub Pages) may not open ws:// to the robot.
  if (location.protocol === "https:") return alert("Over WiFi the dashboard must run from this PC: START_DASHBOARD.bat (http://localhost:8780). The GitHub Pages copy (https) cannot open a plain ws:// link to EVE.");
  if (serial.port) await disconnect();
  const addr = $("wsAddr").value.trim() || $("wsAddr").placeholder;
  try { localStorage.setItem(WS_KEY, addr); } catch {}
  const ws = new WebSocket(`ws://${addr.includes(":") ? addr : addr + ":81"}/`);
  let opened = false;
  net.ws = ws;
  net.buf = "";
  setLink("wifi", true);
  pill("pLink", "warn", "connecting to " + addr);
  ws.onopen = () => {
    opened = true;
    pill("pLink", "ok", addr);
    consoleAdd("WiFi link open: " + addr, "sys");
    startPolling();
  };
  ws.onmessage = (e) => { net.buf = splitLines(net.buf + e.data, handleLine); };
  ws.onclose = () => {
    if (net.ws !== ws) return;  // closed by wsDisconnect
    wsDisconnect();
    pill("pLink", "bad", opened ? "lost" : "no answer");
    consoleAdd(opened ? "WiFi link lost"
      : `WiFi link failed: no answer from ${addr} port 81 (same WiFi? Main firmware 0.4.0 or newer?)`, "sys");
  };
}

function wsDisconnect() {
  const ws = net.ws;
  if (!ws) return;
  net.ws = null;
  serial.timers.forEach(clearInterval);
  serial.timers = [];
  setLink("wifi", false);
  pill("pLink", "", "–");
  if (ws.readyState === WebSocket.OPEN) consoleAdd("WiFi link closed", "sys");
  ws.close();
}

$("wsAddr").onkeydown = (e) => { if (e.key === "Enter" && !net.ws) wsConnect(); };

// ---------------------------------------------------------------- incoming lines
const state = { status: null, net: null, sensors: null, scan: [], vision: {} };

function handleLine(line) {
  const m = line.match(/^@(\w+) (.*)$/);
  if (m) {
    consoleAdd(line, "js");
    let data;
    try { data = JSON.parse(m[2]); } catch { return; }
    onJson(m[1], data);
    return;
  }
  consoleAdd(line);
  if (line.startsWith("EVE: ")) chatAdd(line.slice(5), false);
  const v = line.match(/^vision: (\{.*\})$/);
  if (v) { try { onVision(JSON.parse(v[1])); } catch {} }
  if (/^(backend|wifi|setup|vision): /.test(line) && !v) event(line);
  if (/^record: |^end the conversation first/.test(line)) $("actInfo").textContent = line;
  if (/^servo: /.test(line)) $("headInfo").textContent = line;
  if (/^EVE Main boot/.test(line)) { event("EVE Main restarted"); setTimeout(() => { send("#status"); send("#net"); }, 1500); }
  if (/^(Guru Meditation|abort\(\)|Backtrace)/.test(line)) event("crash: " + line);
}

function onJson(tag, d) {
  if (tag === "status") renderStatus(d);
  else if (tag === "sensors") renderSensors(d);
  else if (tag === "net") onNet(d);
  else if (tag === "scan") renderScan(d);
  else if (tag === "head") renderHead(d);
  else if (tag === "test") renderTest(d);
  else if (tag === "ota") onOta(d);
  else if (tag === "name") renderName(d);
  else if (tag === "profile") renderProfile(d);
  else if (tag === "sleep") renderSleep(d, true);
  else if (tag === "mood") renderMood(d);
  else if (tag === "volume") renderVolume(d.volume);
  else if (tag === "openai") renderOpenai(d);
  else if (tag === "vision") event(d.error ? "Vision address: " + d.error : "Vision address sent: " + (d.main_ip || "cleared (mDNS)"));
  else if (tag === "error") event("EVE: unknown command " + JSON.stringify(d));
}

function renderStatus(d) {
  state.status = d;
  $("oldFw").hidden = true;
  if (d.ip) $("wsAddr").placeholder = d.ip;  // EVE's address for the WiFi link
  $("tUp").textContent = fmtUptime(d.uptime_s);
  $("tChip").textContent = d.chip || "–";
  $("tHeap").textContent = d.heap ? Math.round(d.heap / 1024) + " KB" : "–";
  $("tFw").textContent = d.version ? `firmware v${d.version} (${d.fw})` : "firmware " + (d.fw || "–") + " (no version: older build)";
  $("tBackend").textContent = d.backend ? (d.conversation ? "talking" : "connected") : "offline";
  $("tBackendAddr").textContent = d.backend_addr || "not found yet";
  pill("pBackend", d.backend ? "ok" : d.backend_addr ? "warn" : "bad", d.backend ? (d.conversation ? "in conversation" : "connected") : d.backend_addr ? "connecting" : "not found");
  // Vision link (Main 0.8.1+): transport, Vision's IP, TCP sessions since boot (more than 1 = reconnected).
  $("tVLink").textContent = !d.vision ? "offline" : d.vision_link === "uart" ? "UART" : d.vision_link === "tcp" ? "TCP (WiFi)" : d.vision_link || "–";
  const vSub = [d.vision_ip || "IP unknown"];
  if (d.vision_sessions !== undefined) vSub.push(d.vision_sessions + " TCP session" + (d.vision_sessions === 1 ? "" : "s"));
  if (d.vision_last_drop) vSub.push("last close: " + d.vision_last_drop);
  $("tVLinkSub").textContent = vSub.join(" · ");
  $("tVLinkSub").title = $("tVLinkSub").textContent;
  // Ask Vision for its version once each time it comes online (the answer arrives as a "vision: {...}" line).
  if (d.vision && !state.vision.online) send(JSON.stringify({ cmd: "status" }));
  state.vision.online = d.vision;
  state.vision.link = d.vision_link;  // "uart", "tcp" (Main 0.8.0+) or "wifi" (older), "none"; missing before Main 0.5.0
  const vv = state.vision.version ? ", v" + state.vision.version : "";
  pill("pVision", d.vision ? (d.vision_link !== "uart" ? "warn" : "ok") : "bad", d.vision ? "online" + visionVia() + vv : "offline");
  if (d.setup) pill("pWifi", "warn", "EVE-Setup page open");
  renderToggles(d.toggles || {});
  renderSleep(d.sleep, false);
  renderMood(d.mood);
  renderVolume(d.volume);
  if (d.name && document.activeElement !== $("rName")) $("rName").value = d.name;
  $("backendNow").innerHTML = d.backend_addr
    ? `In use: <b>${esc(d.backend_addr)}</b> ${d.backend ? '<span class="badge ok">connected</span>' : '<span class="badge">connecting</span>'}`
    : "Not found yet. Start the backend on the PC (python -m eve_backend).";
}

const TOGGLES = [
  ["s", "Sensor lines every second (serial)"],
  ["f", "Frame time and free heap (serial)"],
  ["v", "Link status lines (WiFi, backend)"],
  ["u", "Vision events (face, lost, heartbeat)"],
  ["g", "Head follows the face Vision sees"],
  ["e", "Greet known faces by name"],
];
function renderToggles(t) {
  const box = $("toggles");
  if (!box.childElementCount) {
    box.innerHTML = TOGGLES.map(([k, label]) =>
      `<div class="toggle"><span>${esc(label)} <span class="badge">${k}</span></span><label class="switch"><input type="checkbox" data-toggle="${k}"><span></span></label></div>`).join("");
    box.querySelectorAll("input").forEach((i) => (i.onchange = async () => {
      await send(i.dataset.toggle);
      setTimeout(() => send("#status"), 250);
    }));
  }
  box.querySelectorAll("input").forEach((i) => (i.checked = !!t[i.dataset.toggle]));
}

function renderSensors(d) {
  state.sensors = d;
  const dist = d.distance_mm;
  $("tDist").textContent = dist == null ? "no sensor" : dist < 0 ? "out of range" : dist + " mm";
  $("tVolt").textContent = d.supply_volts == null ? "no sensor" : d.supply_volts.toFixed(2) + " V";
  $("tCurr").textContent = d.current_ma == null ? "INA219" : d.current_ma + " mA";
  $("tHead").textContent = d.head_yaw_deg == null ? "–" : `${Math.round(d.head_yaw_deg)}° / ${Math.round(d.head_pitch_deg)}°`;
  $("tTouch").textContent = `${d.touch_pad_1 ? "●" : "○"} / ${d.touch_pad_2 == null ? "–" : d.touch_pad_2 ? "●" : "○"}`;
}

function chatAdd(text, me) {
  const box = $("chat");
  if (box.firstElementChild && box.firstElementChild.classList.contains("muted")) box.innerHTML = "";
  const d = document.createElement("div");
  if (me) d.className = "me";
  d.textContent = text;
  box.appendChild(d);
  box.scrollTop = box.scrollHeight;
}
$("btnSay").onclick = async () => {
  const t = $("sayText").value.trim();
  if (t.length < 2) return;
  if (await send(t)) { chatAdd(t, true); $("sayText").value = ""; }
};
$("sayText").onkeydown = (e) => { if (e.key === "Enter") $("btnSay").click(); };

// ---------------------------------------------------------------- control page
// Sleep (Main 0.8.6+): "#sleep" answers "@sleep {asleep, timeout_min, idle_s, voice_wake, voice_rms, voice_ms}",
// also inside @status as "sleep". Fields being edited are not overwritten by the 3 s status refresh.
function renderSleep(s, answer) {
  if (!s) { $("slState").textContent = "Main < 0.8.6"; return; }
  const idle = s.timeout_min ? `, idle ${Math.floor(s.idle_s / 60)}:${String(s.idle_s % 60).padStart(2, "0")} dari ${s.timeout_min} menit` : "";
  $("slState").textContent = s.asleep ? "tidur" : "bangun" + idle;
  $("slState").className = "badge" + (s.asleep ? "" : " ok");
  const set = (id, v) => { if (document.activeElement !== $(id) && (answer || !$(id).dataset.edited)) $(id).value = v; };
  set("slMin", s.timeout_min); set("slRms", s.voice_rms); set("slMs", s.voice_ms);
  if (answer || !$("slVoice").dataset.edited) $("slVoice").checked = !!s.voice_wake;
  if (answer) {
    ["slMin", "slRms", "slMs", "slVoice"].forEach((id) => delete $(id).dataset.edited);
    if (s.error) $("slInfo").textContent = "Error: " + s.error;
  }
}
["slMin", "slRms", "slMs", "slVoice"].forEach((id) => ($(id).oninput = () => ($(id).dataset.edited = "1")));
$("btnSleepSave").onclick = () => {
  const num = (id) => parseInt($(id).value, 10);
  const msg = { voice_wake: $("slVoice").checked };
  if (!isNaN(num("slMin"))) msg.timeout_min = Math.max(0, num("slMin"));
  if (!isNaN(num("slRms"))) msg.voice_rms = num("slRms");
  if (!isNaN(num("slMs"))) msg.voice_ms = num("slMs");
  send("#sleep " + JSON.stringify(msg));
};
// Mood lights (Main 0.8.7+): "#mood" answers "@mood {on, manual, brightness, mood}", also in @status as "mood".
function renderMood(m) {
  if (!m) { $("mdState").textContent = "Main < 0.8.7"; return; }
  $("mdState").textContent = !m.on ? "mati" : m.manual ? "diatur set_lights" : m.mood;
  $("mdState").className = "badge" + (m.on && !m.manual ? " ok" : "");
  $("mdOn").checked = m.on && !m.manual;
  if (document.activeElement !== $("mdPct")) { $("mdPct").value = m.brightness; $("mdPctVal").textContent = m.brightness + "%"; }
}
// Volume (Main 0.8.7+): "#volume [0-100]" answers "@volume {volume}", also "volume" in @status.
function renderVolume(v) {
  if (v == null) { $("volVal").textContent = "Main < 0.8.7"; return; }
  if (document.activeElement !== $("vol")) { $("vol").value = v; $("volVal").textContent = v + "%"; }
}
$("vol").oninput = () => ($("volVal").textContent = $("vol").value + "%");
$("vol").onchange = () => send("#volume " + $("vol").value);
$("mdOn").onchange = () => send("#mood " + JSON.stringify({ on: $("mdOn").checked }));
$("mdPct").oninput = () => ($("mdPctVal").textContent = $("mdPct").value + "%");
$("mdPct").onchange = () => send("#mood " + JSON.stringify({ brightness: parseInt($("mdPct").value, 10) }));
$("btnSleepNow").onclick = () => send("#sleep now");
$("btnSleepWake").onclick = () => send("#sleep wake");
document.querySelectorAll("[data-cmd]").forEach((b) => (b.onclick = () => send(b.dataset.cmd)));
document.querySelectorAll("[data-vision]").forEach((b) => (b.onclick = () => send(b.dataset.vision)));
// "#vision ip [addr|clear]" (Main 0.8.1+): Main forwards it to Vision over the link in use.
$("btnMainIp").onclick = () => send(("#vision ip " + $("visMainIp").value.trim()).trim());
$("btnMainIpClear").onclick = () => send("#vision ip clear");
$("btnRotate").onclick = () => send(JSON.stringify({ cmd: "rotate", deg: Number($("visRotate").value) }));
const nameOk = (n) => /^[A-Za-z0-9 _-]{1,31}$/.test(n) && n !== "unknown";
$("btnEnroll").onclick = () => {
  const n = $("visName").value.trim();
  if (!nameOk(n)) return alert("Use 1-31 letters, digits, space, _ or -.");
  send(JSON.stringify({ cmd: "enroll", id: n }));
};
$("btnForget").onclick = () => {
  const n = $("visName").value.trim();
  if (!nameOk(n)) return alert("Use 1-31 letters, digits, space, _ or -.");
  if (confirm(`Delete every face sample of "${n}" on the Vision board?`)) send(JSON.stringify({ cmd: "forget", id: n }));
};

// Head servos: "#head {yaw, pitch}" on slider release and from the buttons, answered with "@head {...}".
function headSend(arg) { send("#head " + (typeof arg === "string" ? arg : JSON.stringify(arg))); }
function renderHead(d) {
  const info = $("headInfo");
  info.classList.toggle("bad", !d.ok);
  info.classList.toggle("ok", !!d.ok);
  if (!d.ok) { info.textContent = "Error: " + (d.error || "no answer"); return; }
  info.textContent = `OK: yaw ${Math.round(d.yaw_deg)}°, pitch ${Math.round(d.pitch_deg)}°.`;
  $("tHead").textContent = `${Math.round(d.yaw_deg)}° / ${Math.round(d.pitch_deg)}°`;
  for (const [id, v] of [["yaw", d.yaw_deg], ["pitch", d.pitch_deg]]) {
    $(id).value = Math.round(v);
    $(id + "Val").textContent = Math.round(v) + "°";
  }
}
for (const id of ["yaw", "pitch"]) {
  $(id).oninput = () => ($(id + "Val").textContent = $(id).value + "°");
  $(id).onchange = () => headSend({ [id]: Number($(id).value) });
}
document.querySelectorAll("[data-head]").forEach((b) => (b.onclick = () => {
  if (!linked()) return alert("Connect EVE Main first.");
  headSend(b.dataset.head === "center" ? "center" : JSON.parse(b.dataset.head));
}));

// Hardware tests: "#test <name>" answers one "@test {name, ok, detail, ...}" line; "all" ends with a summary.
const TESTS = [["i2c", "I2C bus"], ["tof", "Distance (VL53L0X)"], ["power", "Power (INA219)"], ["imu", "IMU (MPU6050)"],
  ["touch", "Touch pad"], ["wifi", "WiFi"], ["backend", "Backend"], ["vision", "Vision board"], ["mic", "Microphone"],
  ["speaker", "Speaker (3 beeps)"], ["leds", "LED ring"], ["display", "Display"], ["servo", "Head servos (moves)"]];
$("testTable").tBodies[0].innerHTML = TESTS.map(([id, label]) =>
  `<tr><td>${label}</td><td><span class="badge" id="tb-${id}">–</span></td><td class="small" id="td-${id}"></td>
   <td style="text-align:right"><button class="btn sm" data-test="${id}">Run</button></td></tr>`).join("");
function runTests(name) {
  if (!linked()) return alert("Connect EVE Main first.");
  for (const [id] of name === "all" ? TESTS : [[name]]) {
    $("tb-" + id).className = "badge"; $("tb-" + id).textContent = "running";
  }
  $("testSummary").className = "note small";
  if (name === "all") $("testSummary").textContent = "Running all tests (about 15 s; the head moves at the end)…";
  send("#test " + name);
}
document.querySelectorAll("[data-test]").forEach((b) => (b.onclick = () => runTests(b.dataset.test)));
$("btnTestAll").onclick = () => runTests("all");
function renderTest(d) {
  if (d.name === "all") {
    $("testSummary").className = "note small " + (d.ok ? "ok" : "bad");
    $("testSummary").textContent = `${now()}: ${d.passed} passed, ${d.failed} failed.`;
    return;
  }
  const badge = $("tb-" + d.name);
  if (!badge) return;
  badge.className = "badge " + (d.ok ? "ok" : "bad");
  badge.textContent = d.ok ? "OK" : "FAIL";
  let html = esc(d.detail || "");
  if (d.name === "mic" && d.rms != null) {  // log scale: rms 10 .. 32768
    const pct = Math.max(0, Math.min(100, (Math.log10(Math.max(d.rms, 10)) - 1) / 3.5 * 100));
    html += `<span class="level"><i style="width:${pct}%"></i></span>`;
  }
  $("td-" + d.name).innerHTML = `${html} <span class="muted">${now()}</span>`;
}

function visionVia() {
  const l = state.vision.link;
  return l === "tcp" || l === "wifi" ? " via WiFi (no UART)" : "";
}
function onVision(d) {
  if (d.t === "status") {
    state.vision.version = d.version || "";  // empty: Vision firmware from before the version number
    $("visionVer").textContent = (d.version ? ", firmware v" + d.version : ", firmware without version") + (d.slot ? " (" + d.slot + ")" : "");
    if (state.vision.online) pill("pVision", state.vision.link !== "uart" ? "warn" : "ok", "online" + visionVia() + (d.version ? ", v" + d.version : ""));
    showBoardFirmware();
  } else if (d.t === "wifi") {
    state.vision.wifi = d;
    if (d.ip) $("fVHost").placeholder = $("cHost").placeholder = d.ip;  // target for updates and the camera
    $("visionInfo").innerHTML = d.ip
      ? `Vision is on <b>${esc(d.ssid)}</b>. Dashboard: <a href="http://${esc(d.ip)}/" target="_blank" rel="noopener">http://${esc(d.ip)}/</a> (login from secrets.h)`
      : `Vision is not on a WiFi network. Saved: ${d.ssids.length ? esc(d.ssids.join(", ")) : "none"}.`;
  } else if (d.t === "ack" && d.cmd === "rotate") {
    event(`Vision picture rotation: ${d.ok ? "saved" : "refused (Vision firmware 0.4.6 or newer?)"}`);
  } else if (d.t === "ack" && d.cmd === "main_ip") {
    event(`Vision Main address: ${d.ok ? "saved, used from the next connect" : "refused (not an IPv4 address?)"}`);
  } else if (d.t === "ack" && d.cmd?.startsWith("wifi_")) {
    event(`Vision ${d.cmd}: ${d.ok ? "ok" : "failed"}`);
  } else if (d.t === "enrolled") {
    event(`Vision enrolled ${d.id}: ${d.ok ? "ok" : "failed"}`);
  } else if (d.t === "people") {
    event("Vision people: " + (d.ids.join(", ") || "none"));
  }
}

// ---------------------------------------------------------------- name & profile page
// "#name [text]" answers "@name {name}"; "#profile [clear | set <field> <value>]" goes through EVE to the
// backend, which keeps the profile, and answers "@profile {profile, saved?, cleared?, error?}".
function renderName(d) {
  const info = $("nameInfo");
  info.className = "note small " + (d.error ? "bad" : "ok");
  if (d.error) { info.textContent = "Error: " + d.error; return; }
  $("rName").value = d.name;
  info.textContent = `${now()}: the robot is called ${d.name}.`;
}
function saveName(name) {
  if (!linked()) return alert("Connect EVE Main first.");
  name = name.replace(/[\x00-\x1f\x7f]/g, " ").trim();
  if (!name) return alert("Type a name first.");
  send("#name " + name);
}
$("btnName").onclick = () => saveName($("rName").value);
$("btnNameReset").onclick = () => saveName("EVE");

const PROFILE_FIELDS = [["name", "pfName"], ["age", "pfAge"], ["health_notes", "pfHealth"], ["mood", "pfMood"], ["mood_note", "pfMoodNote"]];
let shownProfile = {};
function renderProfile(d) {
  const info = $("profileInfo");
  if (d.error) {
    info.className = "note small bad";
    info.textContent = "Error: " + d.error + (d.error.includes("not connected") ? ". Start the backend on the PC and wait until EVE is connected." : "");
    if (!d.profile) return;
  } else {
    info.className = "note small ok";
    info.textContent = d.cleared ? `${now()}: profile deleted on the backend.`
      : d.saved ? `${now()}: saved ${d.saved.length ? d.saved.join(", ") : "(nothing changed)"}.` : `${now()}: loaded from the backend.`;
  }
  shownProfile = d.profile || {};
  for (const [field, id] of PROFILE_FIELDS) $(id).value = shownProfile[field] ?? "";
  $("pfUpdated").textContent = shownProfile.updated_at ? "updated " + new Date(shownProfile.updated_at).toLocaleString() : "nothing saved";
}
// EVE's memory (backend/data/memory.md) and turn-taking settings: straight from the dashboard server on this PC
// (tools/dashboard_server.py /api/memory, /api/turn), not through the robot; the backend reads both at every
// conversation start.
async function brain(path, body) {
  const r = await fetch(path, { method: body ? "POST" : "GET", cache: "no-store",
    headers: { "X-EVE-Dashboard": "1", "Content-Type": "application/json" }, body: body ? JSON.stringify(body) : undefined });
  const d = await r.json().catch(() => ({ error: "no answer (open the dashboard from START_DASHBOARD.bat)" }));
  if (!r.ok || d.error) throw new Error(d.error || r.status);
  return d;
}
async function memLoad() {
  try {
    const d = await brain("api/memory");
    $("memText").value = d.text; $("memText").maxLength = d.max;
    $("memInfo").textContent = `${d.text.length} / ${d.max} karakter`;
  } catch (e) { $("memInfo").textContent = "Tidak bisa dibaca: " + e.message; }
}
$("btnMemLoad").onclick = memLoad;
$("memText").oninput = () => ($("memInfo").textContent = `${$("memText").value.length} / ${$("memText").maxLength > 0 ? $("memText").maxLength : "?"} karakter (belum disimpan)`);
$("btnMemSave").onclick = async () => {
  try { await brain("api/memory", { text: $("memText").value }); await memLoad(); event("EVE memory saved"); }
  catch (e) { $("memInfo").textContent = "Gagal: " + e.message; }
};
function renderTurn(t) {
  $("turnMode").value = t.mode; $("turnEager").value = t.eagerness;
  $("turnMs").value = t.silence_ms; $("turnMsVal").textContent = t.silence_ms + " ms";
  $("turnTh").value = t.threshold; $("turnThVal").textContent = t.threshold;
}
async function turnLoad() {
  try { renderTurn((await brain("api/turn")).turn); } catch (e) { $("turnInfo").textContent = "Tidak bisa dibaca: " + e.message; }
}
$("btnTurnLoad").onclick = turnLoad;
$("turnMs").oninput = () => ($("turnMsVal").textContent = $("turnMs").value + " ms");
$("turnTh").oninput = () => ($("turnThVal").textContent = $("turnTh").value);
$("btnTurnSave").onclick = async () => {
  try {
    renderTurn((await brain("api/turn", { mode: $("turnMode").value, silence_ms: parseInt($("turnMs").value, 10),
      threshold: parseFloat($("turnTh").value), eagerness: $("turnEager").value })).turn);
    $("turnInfo").textContent = "Tersimpan. Berlaku mulai percakapan berikutnya.";
  } catch (e) { $("turnInfo").textContent = "Gagal: " + e.message; }
};
$("btnProfileLoad").onclick = () => linked() ? send("#profile") : alert("Connect EVE Main first.");
$("btnProfileSave").onclick = async () => {
  if (!linked()) return alert("Connect EVE Main first.");
  let sent = 0;
  for (const [field, id] of PROFILE_FIELDS) {
    const value = $(id).value.replace(/[\x00-\x1f\x7f]+/g, " ").trim();  // one serial line per field
    if (value === String(shownProfile[field] ?? "")) continue;
    await send(`#profile set ${field} ${value}`);
    sent++;
  }
  if (!sent) { $("profileInfo").className = "note small"; $("profileInfo").textContent = "Nothing changed."; }
};
$("btnProfileClear").onclick = () => {
  if (!linked()) return alert("Connect EVE Main first.");
  if (confirm("Delete the whole user profile (name, age, health notes, mood) on the backend PC?")) send("#profile clear");
};

// ---------------------------------------------------------------- WiFi page
function onNet(d) {
  if (d.error) { $("scanState").textContent = d.error; event("WiFi: " + d.error); return; }
  if (d.saved) { event(`WiFi "${d.saved}" saved; EVE restarts and joins it`); $("joinBox").hidden = true; return; }
  if (d.removed || d.synced != null || d.backend_saved) { event("WiFi settings updated"); send("#net"); return; }
  state.net = d;
  if (d.wifi) {
    pill("pWifi", d.rssi > -70 ? "ok" : "warn", `${d.ssid} (${d.rssi} dBm)`);
    $("tSsid").textContent = d.ssid; $("tIp").textContent = `${d.ip}, ${d.rssi} dBm`;
  } else {
    pill("pWifi", d.setup ? "warn" : "bad", d.setup ? "EVE-Setup page open" : d.networks?.length ? "connecting" : "no network saved");
    $("tSsid").textContent = d.setup ? "setup" : "offline"; $("tIp").textContent = "–";
  }
  const tb = $("savedTable").tBodies[0];
  tb.innerHTML = (d.networks || []).map((n) =>
    `<tr><td>${esc(n.ssid)} ${d.ssid === n.ssid ? '<span class="badge ok">connected</span>' : ""}</td><td>${n.user ? "Enterprise" : "Personal"}</td>
     <td style="text-align:right"><button class="btn sm" data-remove="${esc(n.ssid)}">Remove</button></td></tr>`).join("")
    || '<tr><td colspan="3" class="muted">Nothing saved yet. Scan and pick a network.</td></tr>';
  tb.querySelectorAll("[data-remove]").forEach((b) => (b.onclick = () => {
    if (confirm(`Remove "${b.dataset.remove}" from EVE (and from Vision)?`)) send("#wifi remove " + JSON.stringify({ ssid: b.dataset.remove }));
  }));
  if (document.activeElement !== $("bHost")) $("bHost").value = d.host || "";
  if (document.activeElement !== $("bPort")) $("bPort").value = d.port || 8765;
}

function bars(rssi) {
  const n = rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
  return `<span class="bars" title="${rssi} dBm">${[5, 8, 11, 14].map((h, i) => `<i class="${i < n ? "on" : ""}" style="height:${h}px"></i>`).join("")}</span>`;
}
let scanTimer = 0;
function renderScan(d) {
  clearTimeout(scanTimer);
  if (!Array.isArray(d)) { $("scanState").textContent = d.error || "scan failed"; return; }
  state.scan = d;
  $("scanState").textContent = `${d.length} network${d.length === 1 ? "" : "s"} found`;
  const tb = $("scanTable").tBodies[0];
  tb.innerHTML = d.map((n, i) =>
    `<tr class="pick" data-i="${i}"><td>${esc(n.ssid)} ${n.saved ? '<span class="badge ok">saved</span>' : ""}</td><td>${bars(n.rssi)}</td><td>${n.auth}</td><td style="text-align:right"><button class="btn sm">Choose</button></td></tr>`).join("");
  tb.querySelectorAll("tr").forEach((tr) => (tr.onclick = () => pickNetwork(d[tr.dataset.i])));
}
function pickNetwork(n) {
  $("joinBox").hidden = false;
  $("jSsid").value = n?.ssid || "";
  $("jEnt").hidden = n?.auth !== "enterprise";
  $("jPass").value = "";
  $("jPass").disabled = n?.auth === "open";
  $("jPass").placeholder = n?.saved ? "empty = keep the saved password" : n?.auth === "open" ? "open network" : "";
  (n?.auth === "open" ? $("btnJoin") : $("jPass")).focus();
}
$("btnScan").onclick = async () => {
  if (!linked()) return alert("Connect EVE Main first.");
  $("scanState").textContent = "scanning (a few seconds)…";
  clearTimeout(scanTimer);
  scanTimer = setTimeout(() => {
    $("scanState").textContent = state.status
      ? "No answer from EVE. Try again; see the Serial page for errors."
      : "No answer: the board does not run the dashboard firmware yet. Flash the Main firmware on the Flash page first.";
  }, 20000);
  await send("#scan");
};
$("jShow").onchange = () => ($("jPass").type = $("jShow").checked ? "text" : "password");
$("btnJoinCancel").onclick = () => { $("joinBox").hidden = true; $("jPass").value = ""; };
$("btnJoin").onclick = async () => {
  const ssid = $("jSsid").value.trim();
  const pass = $("jPass").value;
  if (!ssid) return alert("Choose or type a network name.");
  if (pass && (pass.length < 8 || pass.length > 63) && $("jEnt").hidden) return alert("A WPA password has 8 to 63 characters.");
  const msg = { ssid, pass };
  if (!$("jEnt").hidden) { msg.user = $("jUser").value.trim(); msg.identity = $("jIdent").value.trim(); }
  // Not shown in the console: the line holds the password.
  if (!linked()) return alert("Connect EVE Main first.");
  await send("#wifi add " + JSON.stringify(msg), `#wifi add {"ssid":${JSON.stringify(ssid)},"pass":"…"}`);
  $("jPass").value = "";
  $("scanState").textContent = "sent, waiting for EVE…";
  setTimeout(() => {
    if (!$("joinBox").hidden) $("scanState").textContent = "No answer from EVE: flash the Main firmware with the dashboard commands first (Flash page).";
  }, 10000);
};
$("jPass").onkeydown = (e) => { if (e.key === "Enter") $("btnJoin").click(); };
$("btnNet").onclick = () => send("#net");
$("btnSync").onclick = () => send("#wifi sync");
// OpenAI direct mode (Main 0.9.0+): the key goes over USB serial only, and is masked in the serial log.
function renderOpenai(d) {
  if (d.error) { event("OpenAI settings: " + d.error); return; }
  const mode = { backend: "using the backend now", direct: "ready: talks to OpenAI directly", none: "off" }[d.mode] || d.mode;
  $("openaiNow").innerHTML = d.key_set
    ? `Key saved (…${esc(d.key_end || "")}), model <b>${esc(d.model)}</b>: ${esc(mode)}`
    : `No key saved: direct mode off. Model <b>${esc(d.model)}</b>`;
  if (!$("oModel").value) $("oModel").value = d.model || "";
}
$("btnOpenai").onclick = () => send("#openai");
$("btnOpenaiSave").onclick = async () => {
  if (!serial.writer) { event("Connect EVE by USB to save the OpenAI key (it is not sent over WiFi)."); return; }
  const key = $("oKey").value.trim();
  const msg = { key };
  if ($("oModel").value.trim()) msg.model = $("oModel").value.trim();
  await send("#openai " + JSON.stringify(msg), "#openai " + JSON.stringify({ ...msg, key: key ? "…" + key.slice(-4) : "" }));
  $("oKey").value = "";
};
$("btnBackendSave").onclick = () => {
  const port = parseInt($("bPort").value, 10) || 8765;
  send("#backend " + JSON.stringify({ host: $("bHost").value.trim(), port }));
};

// ---------------------------------------------------------------- serial page
$("btnTx").onclick = async () => { const t = $("txLine").value; if (t.trim() && (await send(t.trim()))) $("txLine").value = ""; };
$("txLine").onkeydown = (e) => { if (e.key === "Enter") $("btnTx").click(); };
$("btnClear").onclick = () => { $("console").innerHTML = ""; };
$("btnSaveLog").onclick = () => {
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([consoleLines.join("\n")], { type: "text/plain" }));
  a.download = `eve-serial-${new Date().toISOString().slice(0, 19).replace(/:/g, "")}.txt`;
  a.click();
};

// ---------------------------------------------------------------- camera (Vision board)
// Status and the preview switch go through the local helper (/api/vision: Vision's API has no CORS);
// the picture is Vision's MJPEG stream, loaded straight into the <img>.
const CAM_KEY = "eve-cam";
const cam = { on: false, last: "" };
try { const c = JSON.parse(localStorage.getItem(CAM_KEY) || "{}"); $("cHost").value = c.host || ""; $("cUser").value = c.user || ""; } catch {}
const camHost = () => $("cHost").value.trim() || $("cHost").placeholder;

async function visionApi(action, args) {
  if (!local.on) throw new Error("the camera needs this page from START_DASHBOARD.bat (local helper)");
  const r = await fetch("api/vision", {
    method: "POST", headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ host: camHost(), user: $("cUser").value || "admin", pass: $("cPass").value || "admin", action, args }),
  });
  const j = await r.json();
  if (!r.ok) throw new Error(j.error || "HTTP " + r.status);
  return j;
}

function renderCam(s) {
  // Vision 0.4.6+ turns the picture itself; 90/270 give a portrait (240x320) frame.
  const portrait = s.rotate === 90 || s.rotate === 270;
  document.querySelector(".cam").style.cssText = portrait ? "aspect-ratio:3/4;max-width:360px;margin:0 auto" : "";
  if (s.rotate !== undefined) $("visRotate").value = String(s.rotate);
  const known = s.present && s.id && s.id !== "unknown";
  $("camFace").hidden = !s.present;
  $("camFace").className = "face" + (known ? " known" : "");
  $("camFace").textContent = s.present ? `${known ? s.id : "unknown"} ${s.conf ? Math.round(s.conf * 100) + "%" : ""}` : "";
  $("camInfo").textContent = `${s.present ? `${s.faces} face${s.faces === 1 ? "" : "s"} in view` : "nobody in view"} · ${s.fps == null ? "–" : s.fps.toFixed(1)} fps · `
    + `${s.people?.length ?? 0} people enrolled · Vision v${s.version || "?"}`;
  const who = s.present ? (known ? s.id : "unknown") : "";
  if (who && who !== cam.last) {
    const el = $("camSeen");
    el.textContent = `${now()}  ${who}${s.conf ? " (" + Math.round(s.conf * 100) + "%)" : ""}\n` + el.textContent.slice(0, 3000);
  }
  cam.last = who;
}

async function camStart() {
  $("btnCam").disabled = true;
  try {
    await facesPreviewStop();  // Vision serves one viewer at a time
    await visionApi("stream_on");
    const s = await visionApi("status");
    $("camImg").src = `http://${camHost().replace(/:\d+$/, "")}:${s.stream_port}/stream?t=${encodeURIComponent(s.token)}`;
    $("camImg").hidden = false;
    $("camOff").hidden = true;
    renderCam(s);
    cam.on = true;
    camPoll();
    $("btnCam").textContent = "Stop";
    try { localStorage.setItem(CAM_KEY, JSON.stringify({ host: $("cHost").value.trim(), user: $("cUser").value })); } catch {}
  } catch (e) {
    $("camInfo").textContent = e.message;
  } finally {
    $("btnCam").disabled = false;
  }
}

// One status request at a time: while it streams, Vision sometimes takes seconds to answer.
async function camPoll() {
  while (cam.on) {
    try { renderCam(await visionApi("status")); } catch (e) { $("camInfo").textContent = e.message; }
    await new Promise((r) => setTimeout(r, 500));
  }
}

async function camStop() {
  cam.on = false;
  $("camImg").src = "";  // closes the stream: Vision serves one viewer at a time
  $("camImg").hidden = true;
  $("camOff").hidden = false;
  $("camFace").hidden = true;
  $("btnCam").textContent = "Start";
  try { await visionApi("stream_off"); } catch {}  // preview off again: no JPEG work on Vision
}

$("btnCam").onclick = () => (cam.on ? camStop() : camStart());
$("camImg").onerror = () => { if (cam.on) $("camInfo").textContent = "No picture: the stream stopped (Vision restarted or another viewer has it)."; };

// ---------------------------------------------------------------- faces page (Vision board)
// Enrollment, forgetting and the accuracy test go through the local helper like the camera above (same
// Vision address and login). Vision's /api/status carries the enrollment progress ("enroll") and the
// last face check ("quality"); firmware/vision/src/faces.cpp writes those texts.
const faces = { open: false, preview: false, polling: false, people: [] };
const faceNameOk = (n) => /^[A-Za-z0-9 _-]{1,31}$/.test(n) && n !== "unknown" && n !== "other";

// The preview is Vision's MJPEG stream, which serves one viewer: the Monitor camera stops first.
async function facesPreviewStart() {
  $("btnFcPreview").disabled = true;
  try {
    if (cam.on) await camStop();
    await visionApi("stream_on");
    const s = await visionApi("status");
    $("fcImg").src = `http://${camHost().replace(/:\d+$/, "")}:${s.stream_port}/stream?t=${encodeURIComponent(s.token)}`;
    $("fcImg").hidden = false;
    $("fcOff").hidden = true;
    faces.preview = true;
    $("btnFcPreview").textContent = "Preview off";
    renderFaces(s);
  } catch (e) {
    $("fcVision").textContent = e.message;
  } finally {
    $("btnFcPreview").disabled = false;
  }
}

async function facesPreviewStop() {
  if (!faces.preview) return;
  faces.preview = false;
  $("fcImg").src = "";
  $("fcImg").hidden = true;
  $("fcOff").hidden = false;
  $("fcFace").hidden = true;
  $("btnFcPreview").textContent = "Preview on";
  try { await visionApi("stream_off"); } catch {}
}

// Turns Vision's enrollment text into progress, a hint and the reason a sample was skipped.
//   "Look at the camera: taking 8 samples for X"            started
//   "Sample 3/8 for X taken, now turn slightly right"       sample 3 taken, next hint
//   "Sample 3/8 for X: size 52 px, ...: face too small, ..." sample 3 skipped, reason at the end
//   "Stored 8 samples for X (8 in total)"                   done; "Enroll of X ..." stopped or failed
function parseEnroll(msg) {
  let m = msg.match(/^Look at the camera: taking (\d+) samples for (.+)$/);
  if (m) return { active: true, got: 0, want: +m[1], kind: "", hint: "Look straight at the camera" };
  m = msg.match(/^Sample (\d+)\/(\d+) for .+? taken, now (.+)$/);
  if (m) return { active: true, got: +m[1], want: +m[2], kind: "ok", hint: `Sample ${m[1]} taken. Now ${m[3]}.` };
  m = msg.match(/^Sample (\d+)\/(\d+) for .+?: (.+)$/);
  if (m) {
    const parts = m[3].split(": ");
    const why = parts[parts.length - 1];
    return { active: true, got: +m[1] - 1, want: +m[2], kind: "warn", hint: why.charAt(0).toUpperCase() + why.slice(1),
             detail: parts.length > 1 ? "Last check: " + m[3] : "" };
  }
  if (/^Stored \d+ samples/.test(msg)) return { active: false, done: true, kind: "ok", hint: msg };
  if (/^Enroll of /.test(msg)) return { active: false, kind: "bad", hint: msg };
  return { active: false, kind: "", hint: msg || "Ready" };
}

function renderFaces(s) {
  const portrait = s.rotate === 90 || s.rotate === 270;  // keep the upright 3:4 picture in its own shape
  $("fcCam").style.cssText = portrait ? "aspect-ratio:3/4;max-width:300px;margin:0 auto" : "";
  const known = s.present && s.id && s.id !== "unknown";
  $("fcFace").hidden = !(faces.preview && s.present);
  $("fcFace").className = "face" + (known ? " known" : "");
  $("fcFace").textContent = s.present ? `${known ? s.id : "unknown"} ${known && s.conf ? Math.round(s.conf * 100) + "%" : ""}` : "";
  $("fcVision").textContent = `Vision v${s.version || "?"} at ${camHost()}`;

  const e = parseEnroll(s.enroll || "");
  faces.enrolling = e.active;
  const hint = $("fcHint");
  hint.className = "note" + (e.kind ? " " + e.kind : "");
  hint.textContent = e.hint;
  $("fcDetail").textContent = e.detail || (!e.active && s.present && s.quality ? "Last face check: " + s.quality : "");
  if (e.want) {
    $("fcProg").style.width = Math.round((100 * e.got) / e.want) + "%";
    $("fcProgTx").textContent = `${e.got} / ${e.want} samples`;
  } else if (e.done) {
    $("fcProg").style.width = "100%";
    $("fcProgTx").textContent = "done";
  }
  $("btnFcEnroll").disabled = e.active;

  const people = s.people || [];
  const key = people.map((p) => p.id + ":" + p.samples).join("|");
  if (key !== faces.key) {
    faces.key = key;
    faces.people = people;
    const tb = $("fcPeople").tBodies[0];
    tb.innerHTML = people.map((p) => `<tr><td><b>${esc(p.id)}</b></td><td>${p.samples}</td>`
      + `<td style="text-align:right"><button class="btn sm danger" data-forget="${esc(p.id)}">Forget</button></td></tr>`).join("");
    $("fcEmpty").hidden = people.length > 0;
    const sel = $("fcLabel"), keep = sel.value;
    sel.innerHTML = `<option value="other">someone not enrolled</option>` + people.map((p) => `<option>${esc(p.id)}</option>`).join("");
    if ([...sel.options].some((o) => o.value === keep)) sel.value = keep;
  }
  if (s.samples !== undefined) {
    $("fcStore").textContent = `${s.samples} samples on the ${s.store === "sd" ? "SD card" : "flash"}`
      + (s.room_samples !== undefined ? `, room for ${s.room_samples} more` : "")
      + (s.threshold !== undefined ? ` · match threshold ${s.threshold.toFixed(2)}, margin ${s.margin.toFixed(2)}` : "");
  }
}

const fcPct = (a, b) => (b ? `${Math.round((100 * a) / b)}%` : "–");
const fcScores = (o) => (o && o.n ? `${o.min.toFixed(2)} / ${o.avg.toFixed(2)} / ${o.max.toFixed(2)} (${o.n})` : "–");

function renderFcTest(t) {
  const n = t.frames;
  const rows = [
    ["Status", t.active ? `running, in front of the camera: ${t.label === "other" ? "someone not enrolled" : t.label}` : "stopped"],
    ["Checks / skipped (poor view)", `${n} / ${t.skipped}`],
    ["Correct", `${t.correct} (${fcPct(t.correct, n)})`],
    ["Wrong person (false accept)", `${t.false_accept} (${fcPct(t.false_accept, n)})`],
    ["Not recognised (false reject)", `${t.false_reject} (${fcPct(t.false_reject, n)})`],
    ["Own-person score min / avg / max", fcScores(t.genuine)],
    ["Best other-person score min / avg / max", fcScores(t.impostor)],
    ["Suggested threshold", t.suggested_threshold !== undefined
      ? t.suggested_threshold.toFixed(2) + (t.genuine_pass_at_suggested !== undefined ? `, own person passes ${Math.round(100 * t.genuine_pass_at_suggested)}% of checks` : "")
      : "needs a test with someone not enrolled (or two enrolled people)"],
  ];
  $("fcTest").tBodies[0].innerHTML = rows.map(([k, v]) => `<tr><td class="muted">${esc(k)}</td><td>${esc(v)}</td></tr>`).join("");
  faces.testActive = t.active;
}

async function refreshFcTest() {
  try { renderFcTest(await visionApi("test")); } catch (e) { $("fcTestMsg").textContent = e.message; }
}

// Polls while the page is open, and until a running enrollment ends. One request at a time: while it
// streams, Vision sometimes takes seconds to answer.
async function facesPoll() {
  if (faces.polling) return;
  faces.polling = true;
  let first = true;
  while (faces.open || faces.enrolling) {
    try {
      renderFaces(await visionApi("status"));
      if (first || faces.testActive) await refreshFcTest();
      first = false;
    } catch (e) {
      $("fcVision").textContent = e.message;
    }
    await new Promise((r) => setTimeout(r, 700));
  }
  faces.polling = false;
}

function facesOpen(open) {
  faces.open = open;
  if (open) {
    $("fcNoHelper").hidden = local.on;
    if (local.on) facesPoll();
  } else {
    facesPreviewStop();  // no JPEG work on Vision while nobody looks
  }
}

$("btnFcPreview").onclick = () => (faces.preview ? facesPreviewStop() : facesPreviewStart());
$("fcImg").onerror = () => { if (faces.preview) $("fcHint").textContent = "No picture: the stream stopped (Vision restarted or another viewer has it)."; };
$("btnFcEnroll").onclick = async () => {
  const name = $("fcName").value.trim();
  if (!faceNameOk(name)) return alert("Use 1-31 letters, digits, space, _ or - (not \"unknown\" or \"other\").");
  if (faces.people.some((p) => p.id === name) && !confirm(`${name} is already enrolled. Add more samples?`)) return;
  const n = Math.min(15, Math.max(1, Number($("fcCount").value) || 8));
  try {
    const r = await visionApi("enroll", { name, n });
    if (!r.ok) return alert(r.msg);
    faces.enrolling = true;
    $("fcProg").style.width = "0%";
    facesPoll();
  } catch (e) {
    alert(e.message);
  }
};
$("fcPeople").onclick = async (ev) => {
  const name = ev.target.dataset?.forget;
  if (!name || !confirm(`Delete every face sample of "${name}" on the Vision board?`)) return;
  try {
    const r = await visionApi("forget", { name });
    if (!r.ok) alert(r.msg);
    renderFaces(await visionApi("status"));
  } catch (e) {
    alert(e.message);
  }
};
async function testSet(args) {
  try {
    const r = await visionApi("test_set", args);
    $("fcTestMsg").textContent = r.ok ? "" : r.msg;
  } catch (e) {
    $("fcTestMsg").textContent = e.message;
  }
  refreshFcTest();
}
$("btnFcTestStart").onclick = () => testSet({ on: 1, label: $("fcLabel").value });
$("btnFcTestStop").onclick = () => testSet({ on: 0 });
$("btnFcTestReset").onclick = () => { if (confirm("Clear the test totals?")) testSet({ on: 0, reset: 1 }); };

// ---------------------------------------------------------------- local helper (START_DASHBOARD.bat)
const local = { on: false, info: null };
async function probeHelper() {
  try {
    const r = await fetch("api/info", { cache: "no-store" });
    if (!r.ok) throw 0;
    local.info = await r.json();
    local.on = true;
    pollBackend();
    $("hostInfo").textContent = `Local dashboard on ${local.info.hostname}` + (local.info.ip ? ` (${local.info.ip})` : "");
    $("btnBackendHere").hidden = !local.info.ip;
    $("btnBackendHere").textContent = `Use this PC (${local.info.ip})`;
    $("fBuildBtns").hidden = false;
    if (local.info.ssid) $("scanState").textContent = `This PC is on "${local.info.ssid}".`;
  } catch {
    $("bkNoHelper").hidden = false;
    $("bkGrid").hidden = true;
    $("hostInfo").textContent = location.protocol === "file:" ? "Opened as a file: use START_DASHBOARD.bat for building and this PC's address." : "Web version (GitHub Pages).";
  }
}
$("btnBackendHere").onclick = () => {
  if (!local.info?.ip) return;
  $("bHost").value = local.info.ip;
  send("#backend " + JSON.stringify({ host: local.info.ip, port: parseInt($("bPort").value, 10) || 8765 }));
};

// ---------------------------------------------------------------- connection status (WiFi page, Indonesian)
// The local helper runs the backend (/api/backend); EVE's side comes from #status / #net over the current link.
const bk = { last: null };
const subnet = (ip) => (ip || "").split(".").slice(0, 3).join(".");

async function backendApi(path, method = "GET") {
  const r = await fetch("api/" + path, { method, cache: "no-store" });
  const j = await r.json();
  if (!r.ok) throw new Error(j.error || "HTTP " + r.status);
  return j;
}

function backendHint(b) {
  const s = state.status, eveSsid = state.net?.ssid;
  if (!b.running) return ["bad", "Backend belum jalan: klik <b>Start backend</b>."];
  if (s && s.ip && b.ip && subnet(s.ip) !== subnet(b.ip))
    return ["warn", `Laptop (${esc(b.ip)}) dan EVE (${esc(s.ip)}) ada di jaringan berbeda. Sambungkan keduanya ke WiFi yang sama, atau tambahkan WiFi laptop ke EVE di sebelah kanan.`];
  if (eveSsid && b.ssid && eveSsid !== b.ssid)
    return ["warn", `EVE di WiFi "${esc(eveSsid)}", laptop di "${esc(b.ssid)}". Kalau EVE tidak tersambung, tambahkan "${esc(b.ssid)}" ke EVE.`];
  if (b.announced_ip && b.ip && b.announced_ip !== b.ip) return ["warn", "IP laptop baru berubah: backend mengumumkan IP baru dalam 10 detik."];
  if ((s && s.backend) || b.robot) return ["ok", "EVE tersambung ke backend."];
  if (!linked()) return ["", "Klik <b>Connect</b> (USB atau WiFi) supaya dashboard bisa melihat status EVE juga."];
  return ["warn", "EVE belum tersambung ke backend. Klik <b>Cek koneksi</b>."];
}

function renderBackend(b) {
  bk.last = b;
  $("bkRun").innerHTML = b.running
    ? `<span class="badge ok">jalan</span> port ${b.port}${b.pid ? ", PID " + b.pid : ""}`
    : `<span class="badge bad">mati</span>${b.autostart_off ? " (dihentikan lewat Stop)" : ""}`;
  $("bkIp").textContent = b.ip || "tidak ada jaringan";
  $("bkSsid").textContent = b.ssid || "–";
  $("bkAnn").textContent = b.announced_ip ? `ws://${b.announced_ip}:${b.port}` : "–";
  const s = state.status;
  $("bkEve").innerHTML = s
    ? `${esc(s.ip || "?")}${state.net?.ssid ? ` di "${esc(state.net.ssid)}"` : ""}, backend ${s.backend ? '<span class="badge ok">tersambung</span>' : '<span class="badge bad">belum</span>'} ${esc(s.backend_addr || "")}`
    : b.robot ? `<span class="badge ok">tersambung</span> dari ${esc(b.robot)} (log backend)` : "belum terlihat (dashboard belum Connect ke EVE)";
  const [cls, text] = backendHint(b);
  $("bkHint").className = "note " + cls;
  $("bkHint").innerHTML = text;
  $("bkHint").hidden = false;
  if (b.ssid && !$("qSsid").value && document.activeElement !== $("qSsid")) $("qSsid").value = b.ssid;
  const log = $("bkLog");
  log.textContent = (b.log || []).join("\n");
  ["btnBkStart", "btnBkRestart", "btnBkStop"].forEach((id) => ($(id).disabled = false));
  $("btnBkStart").disabled = b.running;
  $("btnBkStop").disabled = !b.running;
}

async function pollBackend() {
  if (!local.on || document.hidden) return;
  try { renderBackend(await backendApi("backend")); } catch {}
}

async function backendAction(action) {
  ["btnBkStart", "btnBkRestart", "btnBkStop"].forEach((id) => ($(id).disabled = true));
  try {
    const b = await backendApi("backend/" + action, "POST");
    event("backend: " + b.result);
    renderBackend(b);
    setTimeout(pollBackend, 3000);  // the mDNS announcement takes a few seconds
  } catch (e) {
    event("backend " + action + " failed: " + e.message);
    pollBackend();
  }
}
$("btnBkStart").onclick = () => backendAction("start");
$("btnBkRestart").onclick = () => backendAction("restart");
$("btnBkStop").onclick = () => backendAction("stop");

// The laptop's own WiFi: password from its saved Windows profile (/api/wifikey), never shown. Another network,
// or no saved password: the password field appears and the user types it.
const showPassBox = (msg) => { $("qPassBox").hidden = false; $("qMsg").textContent = msg; $("qPass").focus(); };
$("qSsid").oninput = () => {
  if (bk.last?.ssid && $("qSsid").value.trim() !== bk.last.ssid) showPassBox("WiFi lain: ketik password-nya.");
};
$("btnQuickAdd").onclick = async () => {
  const ssid = $("qSsid").value.trim();
  let pass = $("qPass").value;
  if (!ssid) return alert("Isi nama WiFi.");
  if (!linked()) return alert("Klik Connect ke EVE dulu (USB atau WiFi).");
  if (!pass && $("qPassBox").hidden) {
    let k = {};
    try {
      const r = await fetch("api/wifikey", { method: "POST", headers: { "X-EVE-Dashboard": "1" }, cache: "no-store" });
      k = await r.json();
    } catch {}
    if (k.ssid !== ssid) return showPassBox(`Laptop sekarang di "${k.ssid || "?"}", bukan "${ssid}": ketik password-nya di sini.`);
    if (!k.key) return showPassBox("Password belum tersimpan di Windows, ketik di sini.");
    pass = k.key;
  }
  if (pass && (pass.length < 8 || pass.length > 63)) return alert("Password WPA panjangnya 8 sampai 63 karakter.");
  // Same command as "Save and connect"; not shown in the console because the line holds the password.
  await send("#wifi add " + JSON.stringify({ ssid, pass }), `#wifi add {"ssid":${JSON.stringify(ssid)},"pass":"…"}`);
  $("qPass").value = "";
  pass = "";
  $("qMsg").textContent = "Terkirim. EVE restart dan bergabung dalam sekitar 30 detik.";
  event(`WiFi "${ssid}" dikirim ke EVE: EVE menyimpannya, meneruskan ke Vision, lalu restart.`);
};

// "Cek koneksi": each step ✅/❌ with one line on what to do.
$("btnDiag").onclick = async () => {
  const list = $("diagList");
  list.hidden = false;
  list.innerHTML = "<li>memeriksa…</li>";
  const steps = [];
  const add = (ok, text) => steps.push(`<li>${ok === null ? "➖" : ok ? "✅" : "❌"} ${text}</li>`);
  if (!local.on) {
    add(false, "Dashboard dibuka tanpa server lokal: jalankan <code>START_DASHBOARD.bat</code>.");
    list.innerHTML = steps.join("");
    return;
  }
  if (linked()) { send("#status"); send("#net"); }
  let b, d;
  try { [b, d] = await Promise.all([backendApi("backend"), backendApi("diagnose")]); } catch (e) {
    list.innerHTML = `<li>❌ server dashboard tidak menjawab (${esc(e.message)})</li>`;
    return;
  }
  renderBackend(b);
  add(b.running, b.running ? `Backend jalan di port ${b.port}.` : "Backend tidak jalan: klik <b>Start backend</b>. Kalau langsung mati lagi, lihat log di bawah.");
  add(!!b.ip, b.ip ? `Laptop: ${esc(b.ip)} di WiFi "${esc(b.ssid || "?")}".` : "Laptop tidak punya alamat jaringan: sambungkan ke WiFi.");
  if (b.running) add(b.announced_ip === b.ip, b.announced_ip === b.ip ? "Backend mengumumkan IP laptop yang benar lewat mDNS." : `Backend mengumumkan ${esc(b.announced_ip || "belum ada")}: tunggu 10 detik atau klik <b>Restart</b>.`);
  const fwOk = d.profile === "Private" || d.firewall === true;
  add(d.profile ? fwOk : null, d.profile === "Private" ? "Jaringan Windows: Private (firewall mengizinkan)."
    : d.firewall ? `Jaringan Windows: ${esc(d.profile)}, tapi ada aturan firewall yang mengizinkan Python / port ${b.port}.`
    : d.profile ? `Jaringan Windows: ${esc(d.profile)} dan tidak ada aturan firewall untuk Python / port ${b.port}. Jadikan jaringan Private, atau izinkan Python saat Windows bertanya.` : "Profil jaringan Windows tidak terbaca.");
  await new Promise((r) => setTimeout(r, 1500));  // fresh #status / #net answers
  const s = state.status;
  if (!linked() || !s) add(null, "Status EVE tidak terlihat: klik <b>Connect</b> (USB, atau WiFi dengan alamat EVE).");
  else {
    const same = !b.ip || !s.ip || subnet(b.ip) === subnet(s.ip);
    add(same, same ? `EVE: ${esc(s.ip)}${state.net?.ssid ? ` di WiFi "${esc(state.net.ssid)}"` : ""}, jaringan yang sama dengan laptop.`
      : `EVE ada di ${esc(s.ip)}, laptop di ${esc(b.ip)}: beda jaringan. Tambahkan WiFi laptop ke EVE (kotak di atas).`);
    add(!!s.backend, s.backend ? `EVE tersambung ke backend ${esc(s.backend_addr)}.`
      : `EVE belum tersambung ke backend${s.backend_addr ? " (mencoba " + esc(s.backend_addr) + ")" : ""}. Kalau mDNS diblokir jaringan, klik <b>Use this PC</b> di bawah.`);
  }
  list.innerHTML = steps.join("");
};
setInterval(pollBackend, 5000);

// ---------------------------------------------------------------- flashing
const BOARDS = [
  { id: "main", name: "EVE Main (ESP32-C5, USB-UART / CH343)", chip: "ESP32-C5" },
  { id: "vision", name: "EVE Vision (ESP32-S3 CAM, USB-UART port)", chip: "ESP32-S3" },
];
let manifest = null;
$("fBoard").innerHTML = BOARDS.map((b) => `<option value="${b.id}">${esc(b.name)}</option>`).join("");

async function loadManifest() {
  $("fManifest").textContent = "Looking for firmware…";
  try {
    const r = await fetch("firmware/manifest.json", { cache: "no-store" });
    if (!r.ok) throw new Error(r.status === 404 ? "no firmware/manifest.json" : "HTTP " + r.status);
    manifest = await r.json();
  } catch (e) {
    manifest = null;
    $("fManifest").innerHTML = `No built firmware found (${esc(e.message)}). ` +
      (local.on ? "Press Build on this PC." : "Use .bin files from this PC, or start START_DASHBOARD.bat.");
    return;
  }
  showBoardFirmware();
}
function boardFirmware() { return manifest?.boards?.find((b) => b.id === $("fBoard").value); }
function showBoardFirmware() {
  const b = boardFirmware();
  if (!manifest) return;
  if (!b || !b.files?.length) {
    $("fManifest").innerHTML = `No firmware for this board yet${b?.error ? ": " + esc(b.error) : ""}.` + (local.on ? " Press Build on this PC." : "");
    return;
  }
  const installed = b.id === "main" ? state.status?.version : state.vision.version;
  $("fManifest").innerHTML = `<b>${esc(b.env)}</b>${b.version ? " v" + esc(b.version) : ""}, built ${esc(b.built || "?")} <span class="badge">${esc(manifest.source || "")}</span>` +
    (installed ? ` <span class="small muted">board has v${esc(installed)}</span>` : "") +
    `<table style="margin-top:6px">${b.files.map((f) => `<tr><td class="small">${esc(f.name)}</td><td class="small">0x${f.offset.toString(16)}</td><td class="small">${f.size ? Math.round(f.size / 1024) + " KB" : ""}</td></tr>`).join("")}</table>`;
}
$("fBoard").onchange = () => {
  const b = BOARDS.find((x) => x.id === $("fBoard").value);
  $("fBoardInfo").textContent = b.id === "main"
    ? "Plug in the Main board's USB-UART port. Flashing keeps WiFi settings and expression images."
    : "Plug in the Vision board's USB-UART (CH343) port, not the OTG webcam port. Flashing keeps faces and WiFi. " +
      "Vision 0.3.0 brings a new partition table (two app slots): flash it once over USB, after that WiFi works too.";
  showBoardFirmware();
  showVia();
};
function showVia() { $("fVisionWifi").hidden = !($("fBoard").value === "vision" && $("fVia").value === "wifi"); }
$("fVia").onchange = showVia;
$("fBoard").onchange();
$("fSource").onchange = () => {
  const files = $("fSource").value === "files";
  $("fFilesBox").hidden = !files;
  $("fBuildBox").hidden = files;
  if (files && !$("fFiles").childElementCount) addFileRow("0x0");
};
function addFileRow(offset = "0x10000") {
  const row = document.createElement("div");
  row.className = "row";
  row.style.marginBottom = "6px";
  row.innerHTML = `<input type="file" accept=".bin" style="flex:1;min-width:0"><input type="text" value="${offset}" style="width:100px;font-family:var(--mono)"><button class="btn sm">✕</button>`;
  row.querySelector("button").onclick = () => row.remove();
  $("fFiles").appendChild(row);
}
$("btnAddFile").onclick = () => addFileRow();
$("fErase").onchange = () => ($("fEraseWarn").hidden = !$("fErase").checked);
$("btnReloadFw").onclick = loadManifest;

function flog(text) { const el = $("fLog"); el.textContent += text + "\n"; el.scrollTop = el.scrollHeight; }

async function collectImages() {
  if ($("fSource").value === "files") {
    const out = [];
    for (const row of $("fFiles").children) {
      const [file, off] = row.querySelectorAll("input");
      if (!file.files[0]) continue;
      const offset = parseInt(off.value, 16);
      if (Number.isNaN(offset)) throw new Error(`bad offset "${off.value}"`);
      out.push({ name: file.files[0].name, offset, data: new Uint8Array(await file.files[0].arrayBuffer()) });
    }
    if (!out.length) throw new Error("choose at least one .bin file");
    return out;
  }
  const b = boardFirmware();
  if (!b?.files?.length) throw new Error("no built firmware for this board");
  const out = [];
  for (const f of b.files) {
    const r = await fetch(new URL(f.url, new URL("firmware/manifest.json", location.href)), { cache: "no-store" });
    if (!r.ok) throw new Error(`${f.name}: HTTP ${r.status}`);
    out.push({ name: f.name, offset: f.offset, data: new Uint8Array(await r.arrayBuffer()) });
  }
  return out;
}

// ---------------------------------------------------------------- update over WiFi (firmware/main/src/ota.h)
const OTA_CHUNK = 8192;  // under the firmware's WebSocket message limit
let otaWaiting = null;   // resolves with the next @ota answer
function otaAnswer() {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => { otaWaiting = null; reject(new Error("no answer from EVE")); }, 15000);
    otaWaiting = (d) => { clearTimeout(timer); resolve(d); };
  });
}
function onOta(d) {
  const w = otaWaiting;
  otaWaiting = null;
  if (w) w(d);
}

async function otaFlash(images) {
  if (!net.ws) throw new Error("connect EVE over WiFi first (choose WiFi next to Connect)");
  // Only the app goes over WiFi; bootloader and partition table need USB.
  const app = images.find((f) => f.offset === 0x10000)?.data;
  if (!app) throw new Error("no app image at 0x10000 (firmware.bin); a merged image at 0x0 only works over USB");
  if (app[0] !== 0xE9) throw new Error("this is not an ESP32 app image");
  let a;
  await send(`#ota begin {"size":${app.length}}`);
  a = await otaAnswer();
  if (!a.ready) throw new Error(a.error || "EVE refused the update");
  for (let pos = 0; pos < app.length; pos += OTA_CHUNK) {
    net.ws.send(app.subarray(pos, pos + OTA_CHUNK));
    a = await otaAnswer();  // one at a time: EVE writes flash slower than WiFi delivers
    if (a.ok === false) throw new Error(a.error);
    $("fProg").style.width = (100 * a.got / app.length).toFixed(1) + "%";
  }
  await send("#ota end");
  a = await otaAnswer();
  if (!a.ok) throw new Error(a.error || "update not accepted");
}

// Vision: one HTTP upload to its dashboard server (firmware/vision/src/web.cpp, /api/ota). Answers the slot.
async function visionOtaFlash(images) {
  const app = images.find((f) => f.offset === 0x10000)?.data;
  if (!app) throw new Error("no app image at 0x10000 (firmware.bin)");
  if (app[0] !== 0xE9) throw new Error("this is not an ESP32 app image");
  if (!new TextDecoder("latin1").decode(app).includes("EVE Vision boot")) throw new Error("this is not EVE Vision firmware");
  if (location.protocol === "https:") throw new Error("the Vision board only speaks http: open the dashboard from START_DASHBOARD.bat, not GitHub Pages");
  const host = $("fVHost").value.trim() || $("fVHost").placeholder;
  const auth = "Basic " + btoa(($("fVUser").value || "admin") + ":" + ($("fVPass").value || "admin"));
  const x = await new Promise((resolve, reject) => {
    const x = new XMLHttpRequest();
    x.open("POST", `http://${host}/api/ota`);
    x.setRequestHeader("Authorization", auth);
    x.setRequestHeader("Content-Type", "application/octet-stream");
    x.timeout = 300000;
    x.upload.onprogress = (e) => { if (e.lengthComputable) $("fProg").style.width = (100 * e.loaded / e.total).toFixed(1) + "%"; };
    x.onload = () => resolve(x);
    x.onerror = () => reject(new Error(`no answer from http://${host}/ (address? same WiFi? Vision 0.3.0 or newer, flashed once over USB?)`));
    x.ontimeout = () => reject(new Error("Vision took too long"));
    x.send(app);
  });
  if (x.status === 401) throw new Error("wrong Vision login");
  let j;
  try { j = JSON.parse(x.responseText); } catch { throw new Error("HTTP " + x.status); }
  if (!j.ok) throw new Error(j.msg || "update not accepted");
  return j.msg;
}

$("btnFlash").onclick = async () => {
  const board = BOARDS.find((x) => x.id === $("fBoard").value);
  const overWifi = $("fVia").value === "wifi";
  if (!overWifi && !("serial" in navigator)) return alert("Flashing over USB needs Chrome or Edge on a PC.");
  let images;
  try { images = await collectImages(); } catch (e) { return alert(e.message); }
  if (overWifi) {
    $("btnFlash").disabled = true;
    $("fLog").textContent = "";
    $("fProg").style.width = "0";
    $("fState").textContent = "sending over WiFi…";
    try {
      if (board.id === "main") {
        await otaFlash(images);
        $("fState").textContent = "done: EVE restarts into the new firmware; press Connect (WiFi) again in about 15 s";
      } else {
        const slot = await visionOtaFlash(images);
        $("fState").textContent = `done: Vision restarts into ${slot}; it is back in about 10 s`;
      }
      $("fProg").style.width = "100%";
      flog("update over WiFi done");
    } catch (e) {
      if (board.id === "main") try { await send("#ota abort"); } catch {}
      $("fState").textContent = "failed: " + e.message;
      flog("ERROR: " + e.message);
    } finally {
      $("btnFlash").disabled = false;
    }
    return;
  }
  if ($("fErase").checked && !confirm("Erase the whole flash first? Saved WiFi and stored data are lost.")) return;
  $("btnFlash").disabled = true;
  $("fLog").textContent = "";
  $("fProg").style.width = "0";
  // The monitor and esptool cannot share the port: release ours, and pick the port for the board.
  let port = null;
  const hadMonitor = !!serial.port;
  if (hadMonitor && board.id === "main") port = await disconnect();
  else if (hadMonitor) await disconnect();
  let transport = null;
  try {
    if (!port) port = await navigator.serial.requestPort();
    transport = new Transport(port, false);
    const terminal = { clean() {}, writeLine: flog, write: (t) => flog(t) };
    const loader = new ESPLoader({ transport, baudrate: 460800, romBaudrate: BAUD, terminal });
    $("fState").textContent = "connecting (hold BOOT and tap RESET if this hangs)…";
    const chip = await loader.main();
    flog("chip: " + chip);
    if (!chip.toUpperCase().includes(board.chip.replace("ESP32-", ""))) {
      throw new Error(`this is ${chip}, not ${board.chip}: wrong board or port`);
    }
    if ($("fErase").checked) { $("fState").textContent = "erasing…"; await loader.eraseFlash(); }
    $("fState").textContent = "writing…";
    const total = images.reduce((s, f) => s + f.data.length, 0);
    const done = new Array(images.length).fill(0);
    await loader.writeFlash({
      fileArray: images.map((f) => ({ data: f.data, address: f.offset })),
      flashMode: "keep", flashFreq: "keep", flashSize: "keep",
      eraseAll: false, compress: true,
      reportProgress: (i, written) => {
        done[i] = written;
        $("fProg").style.width = (100 * done.reduce((a, b) => a + b, 0) / total).toFixed(1) + "%";
      },
    });
    $("fProg").style.width = "100%";
    await loader.after("hard_reset");
    $("fState").textContent = "done, the board restarts";
    flog("done");
  } catch (e) {
    $("fState").textContent = "failed: " + e.message;
    flog("ERROR: " + e.message);
  } finally {
    try { if (transport) await transport.disconnect(); } catch {}
    $("btnFlash").disabled = false;
  }
  if (board.id === "main" && port) {
    try { await openPort(port); } catch (e) { flog("monitor did not reopen: " + e.message); }
  }
};

// Building on this PC (local helper only).
$("btnBuild").onclick = async () => {
  const board = $("fBoard").value;
  $("buildLogBox").hidden = false;
  $("bLog").textContent = "";
  $("btnBuild").disabled = true;
  try {
    const r = await fetch("api/build", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ board }) });
    const j = await r.json();
    if (!r.ok) throw new Error(j.error || "HTTP " + r.status);
    let pos = 0;
    for (;;) {
      await new Promise((res) => setTimeout(res, 1000));
      const s = await (await fetch(`api/build?from=${pos}`, { cache: "no-store" })).json();
      $("bLog").textContent += s.log;
      pos = s.next;
      $("bLog").scrollTop = $("bLog").scrollHeight;
      if (!s.running) { $("bLog").textContent += s.ok ? "\nBUILD OK\n" : "\nBUILD FAILED\n"; break; }
    }
    await loadManifest();
  } catch (e) {
    $("bLog").textContent += "\n" + e.message;
  } finally {
    $("btnBuild").disabled = false;
  }
};

// ---------------------------------------------------------------- start
if (!("serial" in navigator)) $("noSerial").hidden = false;
else navigator.serial.addEventListener("disconnect", (e) => { if (e.target === serial.port && !serial.closing) disconnect(true); });
probeHelper().then(loadManifest);
