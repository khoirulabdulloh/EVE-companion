"""Local web server for the EVE dashboard (Python standard library only, no pip install).

    python tools/dashboard_server.py            serve http://localhost:8780/ and open the browser
    python tools/dashboard_server.py --no-open  serve only
    START_DASHBOARD.bat                         the same, by double click (Windows)

The page itself talks to the robot over Web Serial in Chrome or Edge. This server adds what a browser
cannot do on its own:
  /firmware/manifest.json   firmware built on this PC (PlatformIO build folders), for the Flash page
  /firmware/<board>/<file>  the .bin files listed there
  /api/info                 this PC's name, LAN IP (for "Use this PC" as backend) and current WiFi name
  /api/build                POST {"board": "main"|"vision"} runs the PlatformIO build; GET ?from=N reads its log
  /api/vision               POST {"host", "user", "pass", "action", "args"}: asks the Vision board's API for the
                            page: status (who is in view, stream token, enrolled people), the preview switch,
                            guided enrollment, forget, and the accuracy test (VISION_ACTIONS)
  /api/backend              GET: is the backend running, this PC's IP and WiFi, the IP it announced, its log;
                            POST /api/backend/start|stop|restart
  /api/diagnose             GET: Windows network profile and whether the firewall lets the backend in
  /api/wifikey              POST: name and saved password of the WiFi this PC is on now (Windows profile), for
                            "Add this WiFi to EVE"; only for this page (Host and X-EVE-Dashboard checked)
On start it also starts the backend (python -m eve_backend) in the background when nothing listens on its
port, unless --no-backend. `--backend-watchdog` only keeps the backend running (Windows logon task,
tools/install_backend_autostart.ps1).
It listens on 127.0.0.1 only. The only saved WiFi password it reads is the current network's, on request.
"""
import argparse
import base64
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
import webbrowser
from datetime import datetime
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, quote, urlencode, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VISION_ACTIONS = {  # /api/vision action: (Vision route, method, query parameters the page may pass in "args")
    "status": ("/api/status", "GET", ()),
    "stream_on": ("/api/stream?on=1", "POST", ()),
    "stream_off": ("/api/stream?on=0", "POST", ()),
    "enroll": ("/api/enroll", "POST", ("name", "n")),      # guided enrollment; progress in status "enroll"
    "forget": ("/api/forget", "POST", ("name",)),
    "test": ("/api/test", "GET", ()),                       # accuracy test report
    "test_set": ("/api/test", "POST", ("on", "label", "reset")),
}
STATIC = os.path.join(ROOT, "dashboard")
WINDOWS = os.name == "nt"
# Short PlatformIO folders, as in CLAUDE.md (the OneDrive project path is too long for the toolchain).
PIO_CORE = os.environ.get("PLATFORMIO_CORE_DIR") or (r"C:\pio" if WINDOWS else "")
PIO_BUILD = os.environ.get("PLATFORMIO_BUILD_DIR") or (r"C:\pio\build" if WINDOWS else "")

BOARDS = {
    "main": {
        "env": "eve_c5",
        "project": os.path.join(ROOT, "firmware", "main"),
        # Where PlatformIO puts the build: PLATFORMIO_BUILD_DIR\<env>, else the project's .pio\build\<env>.
        "build_dirs": [os.path.join(PIO_BUILD, "eve_c5") if PIO_BUILD else "",
                       os.path.join(ROOT, "firmware", "main", ".pio", "build", "eve_c5")],
        # Same images and offsets as `pio run -t upload` for the C5 (pio project metadata).
        "images": [("bootloader.bin", 0x2000), ("partitions.bin", 0x8000), ("boot_app0.bin", 0xE000), ("firmware.bin", 0x10000)],
    },
    "vision": {
        "env": "eve_vision",
        "project": os.path.join(ROOT, "firmware", "vision"),
        # build.ps1 builds a mirror in C:\pio\eve-vision.
        "build_dirs": [r"C:\pio\eve-vision\.pio\build\eve_vision" if WINDOWS else "",
                       os.path.join(ROOT, "firmware", "vision", ".pio", "build", "eve_vision")],
        # ota_data_initial.bin resets the OTA slot choice (partitions.csv), so a USB flash boots app0.
        "images": [("bootloader.bin", 0x0), ("partitions.bin", 0x8000), ("ota_data_initial.bin", 0x790000),
                   ("firmware.bin", 0x10000)],
    },
}


def find_pio():
    for cand in [shutil.which("pio"), shutil.which("platformio"),
                 os.path.join(PIO_CORE, "penv", "Scripts", "pio.exe") if PIO_CORE else "",
                 os.path.expanduser(r"~\.platformio\penv\Scripts\pio.exe") if WINDOWS else os.path.expanduser("~/.platformio/penv/bin/pio")]:
        if cand and os.path.isfile(cand):
            return cand
    return None


def boot_app0():
    """boot_app0.bin ships with the Arduino-ESP32 framework, not in the build folder."""
    for core in [PIO_CORE, os.path.expanduser("~/.platformio")]:
        if core:
            p = os.path.join(core, "packages", "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin")
            if os.path.isfile(p):
                return p
    return None


def board_files(board_id):
    """(build_dir, [(name, offset, path)]) for the newest build of a board, or (None, error)."""
    b = BOARDS[board_id]
    dirs = [d for d in b["build_dirs"] if d and os.path.isfile(os.path.join(d, "firmware.bin"))]
    if not dirs:
        return None, "not built yet"
    build = max(dirs, key=lambda d: os.path.getmtime(os.path.join(d, "firmware.bin")))
    files = []
    for name, offset in b["images"]:
        path = boot_app0() if name == "boot_app0.bin" else os.path.join(build, name)
        if not path or not os.path.isfile(path):
            return None, f"{name} missing in {build}"
        files.append((name, offset, path))
    return build, files


def firmware_version(build):
    """EVE_FW_VERSION / EVE_VISION_VERSION as compiled into the boot line text of firmware.bin, or None."""
    with open(os.path.join(build, "firmware.bin"), "rb") as f:
        m = re.search(rb"EVE (?:Main|Vision) boot \| firmware ([0-9A-Za-z.\-]+)", f.read())
    return m.group(1).decode() if m else None


def manifest():
    boards = []
    for board_id, b in BOARDS.items():
        build, files = board_files(board_id)
        entry = {"id": board_id, "env": b["env"]}
        if build is None:
            entry["error"] = files
        else:
            built = datetime.fromtimestamp(os.path.getmtime(os.path.join(build, "firmware.bin")))
            entry["built"] = built.strftime("%Y-%m-%d %H:%M")
            version = firmware_version(build)
            if version:
                entry["version"] = version
            entry["files"] = [{"name": n, "offset": o, "size": os.path.getsize(p), "url": f"{board_id}/{n}"} for n, o, p in files]
        boards.append(entry)
    return {"source": "this PC", "boards": boards}


def lan_ip():
    try:  # the adapter with the default route; nothing is sent
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("192.0.2.1", 9))
            return s.getsockname()[0]
    except OSError:
        return ""


def wifi_ssid():
    """Name of the WiFi this PC is on (Windows netsh), or empty. Passwords are never read."""
    if not WINDOWS:
        return ""
    try:
        out = subprocess.run(["netsh", "wlan", "show", "interfaces"], capture_output=True, text=True, timeout=5).stdout
    except (OSError, subprocess.SubprocessError):
        return ""
    m = re.search(r"^\s*SSID\s*:\s*(.+)$", out, re.MULTILINE)
    return m.group(1).strip() if m else ""


def wifi_key():
    """(ssid, password) of the WiFi this PC is on now, from its saved Windows profile, or (ssid, None).
    Only for the "Add this WiFi to EVE" button: the password goes to the page, which sends it to EVE.
    It is never logged or written to a file."""
    if not WINDOWS:
        return "", None
    try:
        out = subprocess.run(["netsh", "wlan", "show", "interfaces"], capture_output=True, text=True, timeout=5,
                             creationflags=NO_WINDOW).stdout
        ssid = re.search(r"^\s*SSID\s*:\s*(.+)$", out, re.MULTILINE)
        profile = re.search(r"^\s*Profile\s*:\s*(.+)$", out, re.MULTILINE)
        if not ssid or not profile:
            return (ssid.group(1).strip() if ssid else ""), None
        out = subprocess.run(["netsh", "wlan", "show", "profile", f"name={profile.group(1).strip()}", "key=clear"],
                             capture_output=True, text=True, timeout=5, creationflags=NO_WINDOW).stdout
    except (OSError, subprocess.SubprocessError):
        return "", None
    key = re.search(r"^\s*Key Content\s*:\s*(.+)$", out, re.MULTILINE)
    return ssid.group(1).strip(), (key.group(1).strip() if key else None)


def powershell(command, timeout=10):
    """Output of one PowerShell command (Windows), or empty."""
    try:
        return subprocess.run(["powershell", "-NoProfile", "-Command", command], capture_output=True, text=True,
                              timeout=timeout, creationflags=NO_WINDOW).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


# ---------------------------------------------------------------- backend (python -m eve_backend)
# The dashboard starts the backend in the background when nothing listens on its port, and the page
# can start, stop and restart it. Its output goes to backend/logs/backend.log (git-ignored).
BACKEND_DIR = os.path.join(ROOT, "backend")
BACKEND_LOG = os.path.join(BACKEND_DIR, "logs", "backend.log")
BACKEND_STOPPED = os.path.join(BACKEND_DIR, "logs", "stopped")  # set by Stop: the watchdog leaves it off
BACKEND_PORT = int(os.environ.get("EVE_BACKEND_PORT", "8765"))
NO_WINDOW = 0x08000000 if WINDOWS else 0  # CREATE_NO_WINDOW


def backend_pid():
    """PID of the process listening on the backend port, -1 if it listens but the PID is unknown, else None."""
    if WINDOWS:
        try:
            out = subprocess.run(["netstat", "-ano", "-p", "TCP"], capture_output=True, text=True, timeout=5,
                                 creationflags=NO_WINDOW).stdout
        except (OSError, subprocess.SubprocessError):
            out = ""
        for line in out.splitlines():
            parts = line.split()
            if len(parts) >= 5 and parts[1].endswith(f":{BACKEND_PORT}") and parts[3] == "LISTENING":
                return int(parts[4])
        return None
    with socket.socket() as s:
        s.settimeout(0.5)
        return -1 if s.connect_ex(("127.0.0.1", BACKEND_PORT)) == 0 else None


def backend_log_tail(lines=15):
    try:
        with open(BACKEND_LOG, "rb") as f:
            f.seek(max(0, os.path.getsize(BACKEND_LOG) - 16384))
            return f.read().decode("utf-8", "replace").splitlines()[-lines:]
    except OSError:
        return []


def backend_start():
    """Starts the backend hidden and detached (it keeps running when the dashboard closes)."""
    if backend_pid():
        return "already running"
    os.makedirs(os.path.dirname(BACKEND_LOG), exist_ok=True)
    if os.path.exists(BACKEND_STOPPED):
        os.remove(BACKEND_STOPPED)
    if os.path.isfile(BACKEND_LOG) and os.path.getsize(BACKEND_LOG) > 1_000_000:
        os.replace(BACKEND_LOG, BACKEND_LOG + ".old")
    # python.exe, not pythonw.exe: the Windows firewall rule that lets EVE in is for python.exe.
    exe = sys.executable
    if os.path.basename(exe).lower() == "pythonw.exe":
        exe = os.path.join(os.path.dirname(exe), "python.exe")
    with open(BACKEND_LOG, "ab") as log:
        log.write(f"--- started by the dashboard {datetime.now():%Y-%m-%d %H:%M:%S} ---\n".encode())
        log.flush()
        subprocess.Popen([exe, "-u", "-m", "eve_backend"], cwd=BACKEND_DIR, stdout=log, stderr=subprocess.STDOUT,
                         stdin=subprocess.DEVNULL, env=dict(os.environ, PYTHONUTF8="1"),
                         creationflags=(NO_WINDOW | 0x00000200) if WINDOWS else 0,  # + CREATE_NEW_PROCESS_GROUP
                         start_new_session=not WINDOWS)
    return "started"


def backend_stop():
    pid = backend_pid()
    os.makedirs(os.path.dirname(BACKEND_STOPPED), exist_ok=True)
    open(BACKEND_STOPPED, "w").close()
    if not pid:
        return "not running"
    if pid < 0:
        return "running, but its PID is unknown: close it by hand"
    if WINDOWS:
        subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True, timeout=10, creationflags=NO_WINDOW)
    else:
        os.kill(pid, 15)
    for _ in range(20):  # wait until the port is free
        if not backend_pid():
            return "stopped"
        time.sleep(0.25)
    return "stop sent, still listening"


def backend_status():
    """What the page shows: running?, this PC's network and what the backend log last said."""
    pid = backend_pid()
    log = backend_log_tail(400)
    announced, robot = "", None
    for line in log:
        m = re.search(r"EVE connects to ws://([\d.]+):\d+", line)
        if m:
            announced = m.group(1)
        m = re.search(r"network address changed: .* -> ([\d., ]+)", line)
        if m:
            announced = m.group(1).split(",")[0].strip()
        if "robot connected from" in line:
            robot = line.split("robot connected from", 1)[1].strip()
        elif "robot disconnected" in line or "--- started by" in line:
            robot = None
    return {"running": bool(pid), "pid": pid if pid and pid > 0 else None, "port": BACKEND_PORT, "ip": lan_ip(),
            "ssid": wifi_ssid(), "announced_ip": announced if pid else "", "robot": robot if pid else None,
            "autostart_off": os.path.exists(BACKEND_STOPPED), "log": log[-15:]}


def diagnose():
    """Slower checks for the "Check connection" button: network profile and the Windows firewall."""
    out = {"profile": "", "firewall": None}
    if not WINDOWS:
        return out
    out["profile"] = powershell("(Get-NetConnectionProfile | Select-Object -First 1).NetworkCategory")
    exe = sys.executable
    if os.path.basename(exe).lower() == "pythonw.exe":
        exe = os.path.join(os.path.dirname(exe), "python.exe")
    # An enabled inbound Allow rule for this python.exe, or for the port, on the current profile.
    # Filters first, then their rules: listing all rules takes over 20 s.
    script = ("$p=(Get-NetConnectionProfile|Select-Object -First 1).NetworkCategory.ToString();"
              "$f=@(Get-NetFirewallApplicationFilter -Program '" + exe.replace("'", "''") + "' -ErrorAction SilentlyContinue)"
              f"+@(Get-NetFirewallPortFilter -Protocol TCP -ErrorAction SilentlyContinue|Where-Object LocalPort -eq '{BACKEND_PORT}');"
              "$ok=$f|Get-NetFirewallRule -ErrorAction SilentlyContinue|Where-Object{$_.Enabled -eq 'True' -and "
              "$_.Direction -eq 'Inbound' -and $_.Action -eq 'Allow' -and ($_.Profile -eq 'Any' -or $_.Profile.ToString() -match $p)};"
              "if($ok){'allow'}else{'none'}")
    answer = powershell(script, timeout=20)
    out["firewall"] = {"allow": True, "none": False}.get(answer)
    return out


class Build:
    """One PlatformIO build at a time; the page polls its log."""

    def __init__(self):
        self.lock = threading.Lock()
        self.log = ""
        self.running = False
        self.ok = None

    def start(self, board_id):
        with self.lock:
            if self.running:
                raise RuntimeError("a build is already running")
            self.running, self.ok, self.log = True, None, ""
        threading.Thread(target=self._run, args=(board_id,), daemon=True).start()

    def _append(self, text):
        with self.lock:
            self.log += text

    def _run(self, board_id):
        b = BOARDS[board_id]
        env = dict(os.environ)
        if PIO_CORE:
            env["PLATFORMIO_CORE_DIR"] = PIO_CORE
        if board_id == "main":
            pio = find_pio()
            if not pio:
                self._append("PlatformIO (pio) not found. Install the PlatformIO IDE extension or `pip install platformio`.\n")
                self._finish(False)
                return
            if WINDOWS:
                env.setdefault("PLATFORMIO_LIBDEPS_DIR", r"C:\pio\libdeps")
                env.setdefault("PLATFORMIO_BUILD_DIR", PIO_BUILD)
            cmd = [pio, "run", "-e", b["env"], "-d", b["project"]]
        else:
            if not WINDOWS:
                cmd = [find_pio() or "pio", "run", "-e", b["env"], "-d", b["project"]]
            else:  # build.ps1 mirrors the project to a short path first
                cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(b["project"], "build.ps1")]
        self._append("$ " + " ".join(cmd) + "\n")
        try:
            p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, cwd=b["project"],
                                 text=True, encoding="utf-8", errors="replace", bufsize=1)
            for line in p.stdout:
                self._append(line)
            self._finish(p.wait() == 0)
        except OSError as e:
            self._append(f"could not start: {e}\n")
            self._finish(False)

    def _finish(self, ok):
        with self.lock:
            self.running, self.ok = False, ok

    def read(self, start):
        with self.lock:
            return {"log": self.log[start:], "next": len(self.log), "running": self.running, "ok": self.ok}


BUILD = Build()


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=STATIC, **kwargs)

    def log_message(self, fmt, *args):  # quiet: only errors
        if args and str(args[1])[:1] in "45":
            super().log_message(fmt, *args)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def _local(self):
        """Personal data (memory.md) and settings only for the dashboard on this PC: other web pages may send
        requests to localhost, the custom header forces a CORS preflight this server never answers, and the
        Host check stops DNS rebinding."""
        host = (self.headers.get("Host") or "").rsplit(":", 1)[0]
        return host in ("localhost", "127.0.0.1") and self.headers.get("X-EVE-Dashboard") == "1"

    def _brain(self, method):
        """/api/memory {text} = backend/data/memory.md, /api/turn {mode, silence_ms, threshold, eagerness}.
        The backend reads both again at every conversation start, so no restart is needed."""
        if not self._local():
            return self._json({"error": "forbidden"}, 403)
        if BACKEND_DIR not in sys.path:
            sys.path.insert(0, BACKEND_DIR)
        from eve_backend.store import MAX_MEMORY_CHARS, MemoryStore, TurnSettings
        path = urlparse(self.path).path
        try:
            data = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0) or 0)) or b"{}") \
                if method == "POST" else {}
            if path == "/api/memory":
                if method == "POST":
                    MemoryStore().set_text(data.get("text", ""))
                return self._json({"text": MemoryStore().text(), "max": MAX_MEMORY_CHARS})
            if method == "POST":
                return self._json({"turn": TurnSettings().set(data)})
            return self._json({"turn": TurnSettings().get()})
        except (ValueError, TypeError) as e:
            return self._json({"error": str(e)}, 400)

    def _json(self, data, code=200):
        body = json.dumps(data).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/api/info":
            return self._json({"hostname": socket.gethostname(), "ip": lan_ip(), "ssid": wifi_ssid()})
        if url.path == "/api/backend":
            return self._json(backend_status())
        if url.path in ("/api/memory", "/api/turn"):
            return self._brain("GET")
        if url.path == "/api/diagnose":
            return self._json(diagnose())
        if url.path == "/api/build":
            start = int(parse_qs(url.query).get("from", ["0"])[0] or 0)
            return self._json(BUILD.read(start))
        if url.path == "/firmware/manifest.json":
            return self._json(manifest())
        m = re.fullmatch(r"/firmware/(main|vision)/([\w.]+\.bin)", url.path)
        if m:
            build, files = board_files(m.group(1))
            path = next((p for n, _, p in (files if build else []) if n == m.group(2)), None)
            if not path:
                return self._json({"error": "not found"}, 404)
            with open(path, "rb") as f:
                data = f.read()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        return super().do_GET()

    def do_POST(self):
        if urlparse(self.path).path == "/api/vision":
            return self._vision()
        if urlparse(self.path).path in ("/api/memory", "/api/turn"):
            return self._brain("POST")
        if urlparse(self.path).path == "/api/wifikey":
            # Other web pages may send requests to localhost: the custom header forces a CORS preflight, which
            # this server never answers, and the Host check stops DNS rebinding.
            host = (self.headers.get("Host") or "").rsplit(":", 1)[0]
            if host not in ("localhost", "127.0.0.1") or self.headers.get("X-EVE-Dashboard") != "1":
                return self._json({"error": "forbidden"}, 403)
            ssid, key = wifi_key()
            return self._json({"ssid": ssid, "key": key})
        m = re.fullmatch(r"/api/backend/(start|stop|restart)", urlparse(self.path).path)
        if m:
            try:
                if m.group(1) == "start":
                    result = backend_start()
                elif m.group(1) == "stop":
                    result = backend_stop()
                else:
                    backend_stop()
                    result = backend_start()
            except (OSError, subprocess.SubprocessError) as e:
                return self._json({"error": str(e)}, 500)
            return self._json({"result": result, **backend_status()})
        if urlparse(self.path).path != "/api/build":
            return self._json({"error": "not found"}, 404)
        try:
            data = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0) or 0)) or b"{}")
            board = data.get("board")
            if board not in BOARDS:
                return self._json({"error": "unknown board"}, 400)
            BUILD.start(board)
        except RuntimeError as e:
            return self._json({"error": str(e)}, 409)
        except ValueError:
            return self._json({"error": "bad request"}, 400)
        return self._json({"started": True})

    def _vision(self):
        """Asks the Vision board's dashboard server (firmware/vision/src/web.cpp) with its login: its /api
        routes answer no CORS, so the page cannot ask directly. The camera picture itself the page loads
        straight from Vision (MJPEG on the stream port, with the token from status)."""
        try:
            data = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0) or 0)) or b"{}")
        except ValueError:
            return self._json({"error": "bad request"}, 400)
        host = str(data.get("host", ""))
        if not re.fullmatch(r"[\w.-]+(:\d{1,5})?", host):
            return self._json({"error": "bad Vision address"}, 400)
        path, method, allowed = VISION_ACTIONS.get(data.get("action"), (None, None, ()))
        if not path:
            return self._json({"error": "unknown action"}, 400)
        args = data.get("args") or {}
        if not isinstance(args, dict):
            return self._json({"error": "bad request"}, 400)
        query = {k: str(v)[:48] for k, v in args.items() if k in allowed}  # Vision reads at most 48 characters
        if query:
            path += "?" + urlencode(query, quote_via=quote)
        login = base64.b64encode(f"{data.get('user', '')}:{data.get('pass', '')}".encode()).decode()
        req = urllib.request.Request(f"http://{host}{path}", method=method, data=b"" if method == "POST" else None,
                                     headers={"Authorization": "Basic " + login})
        try:
            with urllib.request.urlopen(req, timeout=8) as r:  # Vision answers in 0.2 to 4 s while it streams
                return self._json(json.loads(r.read() or b"{}"))
        except urllib.error.HTTPError as e:
            return self._json({"error": "wrong Vision login" if e.code == 401 else f"Vision answered HTTP {e.code}"}, 502)
        except (OSError, ValueError) as e:
            return self._json({"error": f"no answer from http://{host}/ ({e})"}, 502)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8780)
    ap.add_argument("--no-open", action="store_true")
    ap.add_argument("--no-backend", action="store_true", help="do not start the backend")
    ap.add_argument("--backend-watchdog", action="store_true", help="only keep the backend running (no web server)")
    args = ap.parse_args()
    if args.backend_watchdog:
        while True:  # restarts it within 15 s after a crash; Stop on the dashboard turns this off until Start
            if not os.path.exists(BACKEND_STOPPED) and not backend_pid():
                backend_start()
            time.sleep(15)
    if not args.no_backend:
        print(f"Backend: {backend_start()} (log: {os.path.relpath(BACKEND_LOG, ROOT)})")
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    url = f"http://localhost:{args.port}/"
    print(f"EVE dashboard: {url}  (Ctrl+C to stop)")
    if not args.no_open:
        threading.Timer(0.5, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    sys.exit(main())
