#!/usr/bin/env python3
"""
Nova OS 27500 Host Media & Web Engine Relay (port 8095)
Allows Nova Chrome 131 (.NOSP) in VirtualBox (http://10.0.2.2:8095) to:
  1. Stream EVERY frame & synchronized PCM audio of ANY YouTube video at up to
     720x405 (480p HD) / 640x360 (360p) via chunked on-demand yt-dlp + ffmpeg
     extraction with LRU RAM prefetch (no 9-second truncation).
  2. Render ANY modern website using persistent headless Chromium/Edge (CDP) into
     exact X/Y CSS-laid-out JPEG viewport tiles + real interactive bounding boxes
     (<a>, <button>, <input>, <textarea>) with live mouse click & text typing.
  3. Serve local repo fallback assets (/updates.json, /kernels/*, /catalog.json, etc.).
"""
import base64
from collections import OrderedDict
import hashlib
import http.server
import io
import json
import math
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request

USE_WSL = (os.name == "nt" and shutil.which("ffmpeg") is None)
TMP_CACHE = "/tmp/novaos_yt_relay"

_INIT_LOCKS = {}
_LOCK_GUARD = threading.Lock()
_INFO_CACHE = {}            # vid -> {"ts": float, "url": str, "dur": int, "title": str, "author": str}
_PACK_LRU = OrderedDict()   # (vid, start, count, fps, w, h) -> bytes
_PCM_LRU = OrderedDict()    # (vid, start_sec, secs) -> bytes
_CACHE_LOCK = threading.Lock()
_MAX_PACK_CACHE = 4
_MAX_PCM_CACHE = 6


def _lock_for(key: str) -> threading.Lock:
    with _LOCK_GUARD:
        if key not in _INIT_LOCKS:
            _INIT_LOCKS[key] = threading.Lock()
        return _INIT_LOCKS[key]


def _run_tool(cmd, timeout=60):
    if USE_WSL:
        return subprocess.run(["wsl", "--exec", *cmd], capture_output=True, timeout=timeout, check=False)
    return subprocess.run(cmd, capture_output=True, timeout=timeout, check=False)


def _put_lru(cache: OrderedDict, key, val: bytes, limit: int):
    with _CACHE_LOCK:
        if key in cache:
            cache.move_to_end(key)
        cache[key] = val
        while len(cache) > limit:
            cache.popitem(last=False)


def _get_lru(cache: OrderedDict, key):
    with _CACHE_LOCK:
        if key in cache:
            cache.move_to_end(key)
            return cache[key]
    return None


def _parse_dur_str(s: str) -> int:
    s = (s or "").strip()
    if not s:
        return 180
    parts = [int(p) for p in s.split(":") if p.isdigit()]
    if len(parts) == 3:
        return parts[0] * 3600 + parts[1] * 60 + parts[2]
    if len(parts) == 2:
        return parts[0] * 60 + parts[1]
    if len(parts) == 1:
        return parts[0]
    return 180


def resolve_yt_source(vid: str) -> dict:
    safe = "".join(c for c in vid if c.isalnum() or c in "-_") or "aqz-KE-bpKQ"
    with _CACHE_LOCK:
        cur = _INFO_CACHE.get(safe)
        if cur and (time.time() - cur["ts"] < 1800) and cur.get("url"):
            return cur

    lock = _lock_for("info_" + safe)
    with lock:
        with _CACHE_LOCK:
            cur = _INFO_CACHE.get(safe)
            if cur and (time.time() - cur["ts"] < 1800) and cur.get("url"):
                return cur

        yt_url = f"https://www.youtube.com/watch?v={safe}"
        # Use local Python yt_dlp (with deno JS solver) when on Windows, or system yt-dlp on Linux
        yt_cmd = [sys.executable, "-m", "yt_dlp"] if os.name == "nt" else ["yt-dlp"]
        r = subprocess.run([
            *yt_cmd, "--no-playlist", "--no-warnings",
            "-f", "18/22/best[height<=720][vcodec!=none][acodec!=none]/136+140/best[height<=480]/best",
            "-J", yt_url
        ], capture_output=True, text=True, timeout=28, check=False)

        stream_url = ""
        audio_url = ""
        ua = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"
        dur = 180
        title = f"YouTube Video ({safe})"
        author = "YouTube"
        if r.returncode == 0 and r.stdout.strip():
            try:
                j = json.loads(r.stdout)
                dur = max(1, int(float(j.get("duration") or 180)))
                if j.get("title"):
                    title = str(j["title"])[:120]
                if j.get("uploader"):
                    author = str(j["uploader"])[:60]
                hdrs = j.get("http_headers") or {}
                if hdrs.get("User-Agent"):
                    ua = str(hdrs["User-Agent"])
                rf = j.get("requested_formats") or []
                if len(rf) >= 2:
                    stream_url = rf[0].get("url", "")
                    audio_url = rf[1].get("url", "")
                elif j.get("url"):
                    stream_url = j["url"]
                    audio_url = j["url"]
            except Exception:
                pass

        if not stream_url and safe in ("aqz-KE-bpKQ", "YE7VzlLtp-4"):
            stream_url = "https://archive.org/download/BigBuckBunny_328/BigBuckBunny_512kb.mp4"
            audio_url = stream_url
            dur = 596
            title = "Big Buck Bunny 60fps 4K - Blender Open Movie"
            author = "Blender Foundation"

        info = {
            "ts": time.time(),
            "vid": safe,
            "url": stream_url,
            "audio_url": audio_url or stream_url,
            "ua": ua,
            "dur": dur,
            "title": title,
            "author": author,
        }
        with _CACHE_LOCK:
            _INFO_CACHE[safe] = info
        return info


def extract_chunk_nvfr(vid: str, start: int = 0, count: int = 140, fps: int = 20, w: int = 640, h: int = 360) -> bytes:
    safe = "".join(c for c in vid if c.isalnum() or c in "-_") or "aqz-KE-bpKQ"
    fps = max(8, min(60, int(fps)))
    w = max(160, min(768, int(w)))
    h = max(90, min(432, int(h)))
    count = max(16, min(180, int(count)))

    key = (safe, start, count, fps, w, h)
    cached = _get_lru(_PACK_LRU, key)
    if cached:
        _trigger_prefetch(safe, start + count, count, fps, w, h)
        return cached

    info = resolve_yt_source(safe)
    dur = max(1, int(info.get("dur", 180)))
    total_vframes = max(1, dur * fps)
    if start < 0 or start >= total_vframes:
        start = 0

    remain_frames = total_vframes - start
    want_frames = min(count, remain_frames)
    start_sec = start / float(fps)
    chunk_secs = min(15.0, (want_frames / float(fps)) + 0.35)

    stream_url = info.get("url", "")
    ua = info.get("ua", "Mozilla/5.0")
    blobs = []
    if stream_url:
        # Decode exact [start_sec .. start_sec+chunk_secs] directly into JPEG frames in memory/stdout mjpeg!
        cmd = [
            "ffmpeg", "-loglevel", "error", "-y",
            "-user_agent", ua,
            "-ss", f"{start_sec:.3f}", "-t", f"{chunk_secs:.3f}",
            "-i", stream_url,
            "-vf", f"fps={fps},scale={w}:{h}:flags=lanczos",
            "-vframes", str(want_frames),
            "-f", "image2pipe", "-vcodec", "mjpeg", "-q:v", "5", "pipe:1"
        ]
        r = _run_tool(cmd, timeout=45)
        raw = r.stdout
        if raw:
            # Split concatenated MJPEG stream cleanly by SOI (FF D8) .. EOI (FF D9)
            pos = 0
            while len(blobs) < want_frames:
                soi = raw.find(b"\xff\xd8", pos)
                if soi < 0:
                    break
                eoi = raw.find(b"\xff\xd9", soi + 2)
                if eoi < 0:
                    break
                blobs.append(raw[soi:eoi + 2])
                pos = eoi + 2

    if not blobs:
        # Last-resort clean sharp keyframes if stream URL was unavailable
        real_fps = 2
        for fn in ("maxresdefault.jpg", "sddefault.jpg", "hqdefault.jpg", "1.jpg", "2.jpg", "3.jpg"):
            try:
                req = urllib.request.Request(
                    f"https://i.ytimg.com/vi/{safe}/{fn}",
                    headers={"User-Agent": "Mozilla/5.0"}
                )
                d = urllib.request.urlopen(req, timeout=6).read()
                if d and len(d) > 64:
                    blobs.append(d)
            except Exception:
                pass
        if not blobs:
            return b""
        total_vframes = len(blobs)
        start = 0
        fps = real_fps

    hdr = struct.pack("<4sIIII", b"NVFR", total_vframes, dur, fps, len(blobs))
    out = bytearray(hdr)
    for b in blobs:
        out += struct.pack("<I", len(b)) + b
    res = bytes(out)
    _put_lru(_PACK_LRU, key, res, _MAX_PACK_CACHE)

    next_start = start + len(blobs)
    if next_start < total_vframes and len(blobs) >= 8:
        _trigger_prefetch(safe, next_start, count, fps, w, h)
    return res


def extract_pcm_slice(vid: str, start_sec: int = 0, secs: int = 8) -> bytes:
    safe = "".join(c for c in vid if c.isalnum() or c in "-_") or "aqz-KE-bpKQ"
    start_sec = max(0, int(start_sec))
    secs = max(1, min(15, int(secs)))
    key = (safe, start_sec, secs)
    cached = _get_lru(_PCM_LRU, key)
    if cached:
        return cached

    info = resolve_yt_source(safe)
    dur = max(1, int(info.get("dur", 180)))
    if start_sec >= dur:
        start_sec = 0

    stream_url = info.get("audio_url") or info.get("url", "")
    ua = info.get("ua", "Mozilla/5.0")
    pcm = b""
    if stream_url:
        cmd = [
            "ffmpeg", "-loglevel", "error", "-y",
            "-user_agent", ua,
            "-ss", str(start_sec), "-t", str(secs),
            "-i", stream_url,
            "-vn", "-ar", "22050", "-ac", "1", "-f", "s16le", "pipe:1"
        ]
        r = _run_tool(cmd, timeout=30)
        if r.stdout and len(r.stdout) >= 1024:
            pcm = r.stdout

    if not pcm:
        # Soft ambient tone fallback only if audio extraction fails
        sr = 22050
        buf = bytearray()
        for i in range(sr * min(secs, 4)):
            t = i / float(sr)
            val = 0.08 * math.sin(2.0 * math.pi * 220.0 * t)
            buf += struct.pack("<h", int(val * 12000))
        pcm = bytes(buf)

    _put_lru(_PCM_LRU, key, pcm, _MAX_PCM_CACHE)
    return pcm


_PREFETCH_INFLIGHT = set()
_PREFETCH_LOCK = threading.Lock()


def _trigger_prefetch(vid: str, next_start: int, count: int, fps: int, w: int, h: int):
    pkey = (vid, next_start, count, fps, w, h)
    if _get_lru(_PACK_LRU, pkey):
        return
    with _PREFETCH_LOCK:
        if pkey in _PREFETCH_INFLIGHT:
            return
        _PREFETCH_INFLIGHT.add(pkey)

    def _job():
        try:
            extract_chunk_nvfr(vid, next_start, count, fps, w, h)
            ns = int(next_start // max(1, fps))
            sc = max(2, int((count + fps - 1) // max(1, fps)))
            extract_pcm_slice(vid, ns, sc)
        except Exception:
            pass
        finally:
            with _PREFETCH_LOCK:
                _PREFETCH_INFLIGHT.discard(pkey)

    threading.Thread(target=_job, daemon=True).start()


# =============================================================================
# Persistent Headless Chromium/Edge CDP Web Engine (Real CSS Layout + Events)
# =============================================================================

def _find_browser_exe() -> str:
    cands = [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
        "/usr/bin/google-chrome",
        "/usr/bin/chromium",
        "/usr/bin/chromium-browser",
    ]
    for p in cands:
        if os.path.exists(p):
            return p
    return ""


def _browser_major_ver(exe: str) -> str:
    try:
        d = os.path.dirname(exe)
        for name in sorted(os.listdir(d), reverse=True):
            if name and name[0].isdigit() and "." in name:
                maj = name.split(".")[0]
                if maj.isdigit():
                    return maj
    except Exception:
        pass
    return "136"


class SimpleWS:
    def __init__(self, ws_url: str):
        u = urllib.parse.urlparse(ws_url)
        host = u.hostname or "127.0.0.1"
        port = u.port or 80
        path = u.path or "/"
        self.sock = socket.create_connection((host, port), timeout=15)
        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            f"GET {path} HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n"
        )
        self.sock.sendall(req.encode())
        buf = b""
        while b"\r\n\r\n" not in buf:
            ch = self.sock.recv(4096)
            if not ch:
                raise RuntimeError("WS handshake closed")
            buf += ch

    def _recv_exact(self, n: int) -> bytes:
        buf = bytearray()
        while len(buf) < n:
            ch = self.sock.recv(n - len(buf))
            if not ch:
                raise EOFError("WS EOF")
            buf += ch
        return bytes(buf)

    def send_text(self, s: str):
        payload = s.encode("utf-8")
        hdr = bytearray([0x81])
        mask_bit = 0x80
        ln = len(payload)
        if ln < 126:
            hdr.append(mask_bit | ln)
        elif ln < 65536:
            hdr.append(mask_bit | 126)
            hdr += struct.pack("!H", ln)
        else:
            hdr.append(mask_bit | 127)
            hdr += struct.pack("!Q", ln)
        mask = os.urandom(4)
        hdr += mask
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.sock.sendall(bytes(hdr) + masked)

    def recv_text(self) -> str:
        while True:
            b1, b2 = self._recv_exact(2)
            op = b1 & 0x0F
            ln = b2 & 0x7F
            if ln == 126:
                ln = struct.unpack("!H", self._recv_exact(2))[0]
            elif ln == 127:
                ln = struct.unpack("!Q", self._recv_exact(8))[0]
            if b2 & 0x80:
                mask = self._recv_exact(4)
                data = bytearray(self._recv_exact(ln))
                for i in range(ln):
                    data[i] ^= mask[i % 4]
                payload = bytes(data)
            else:
                payload = self._recv_exact(ln)
            if op == 0x8:
                raise EOFError("WS close")
            if op == 0x9:
                # pong
                self.sock.sendall(b"\x8A\x80" + os.urandom(4))
                continue
            if op in (0x1, 0x2):
                return payload.decode("utf-8", "ignore")

    def close(self):
        try:
            self.sock.close()
        except Exception:
            pass


class CdpBrowser:
    def __init__(self):
        self.lock = threading.Lock()
        self.proc = None
        self.ws = None
        self.msg_id = 0
        self.port = 19225
        self.vw = 928
        self.pending_dl = None
        self.cur_ua = ""
        self._frame_jpg = b""
        self._frame_ts = 0.0
        self._frame_thread = None
        self._busy_nav = False

    def _ensure(self, custom_ua: str = ""):
        if self.ws is not None:
            if custom_ua == self.cur_ua:
                try:
                    self._cdp("Runtime.evaluate", {"expression": "1"}, timeout=3)
                    return
                except Exception:
                    self._reset()
            else:
                self._reset()

        exe = _find_browser_exe()
        if not exe:
            raise RuntimeError("No Chromium/Edge executable found on host")

        prof = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".cdp_tmp_profile")
        if os.name == "nt":
            prof = r"C:\Windows\Temp\novaos_chrome_cdp"
        if os.name == "nt":
            prof = rf"C:\Windows\Temp\novaos_cdp_{os.getpid()}"
            try:
                subprocess.run([
                    "powershell", "-NoProfile", "-Command",
                    "Get-CimInstance Win32_Process -Filter \"Name='msedge.exe'\" | Where-Object { $_.CommandLine -match '19225' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"
                ], capture_output=True, timeout=5)
            except Exception:
                pass
        os.makedirs(prof, exist_ok=True)
        maj = _browser_major_ver(exe)
        self.cur_ua = custom_ua
        ua = custom_ua if custom_ua else f"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/{maj}.0.0.0 Safari/537.36"
        self.proc = subprocess.Popen([
            exe, "--headless=new", "--disable-gpu", "--no-sandbox",
            "--disable-dev-shm-usage", "--no-first-run", "--no-default-browser-check",
            "--disable-background-networking", "--enable-javascript",
            "--disable-blink-features=AutomationControlled",
            "--lang=en-US", "--window-size=928,720",
            f"--user-agent={ua}",
            f"--remote-debugging-port={self.port}",
            f"--user-data-dir={prof}", "about:blank"
        ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        ws_url = ""
        for _ in range(40):
            try:
                tabs = json.loads(urllib.request.urlopen(f"http://127.0.0.1:{self.port}/json/list", timeout=1).read())
                for t in tabs:
                    if t.get("type") == "page" and t.get("webSocketDebuggerUrl"):
                        ws_url = t["webSocketDebuggerUrl"]
                        break
                if ws_url:
                    break
            except Exception:
                time.sleep(0.15)
        if not ws_url:
            self._reset()
            raise RuntimeError("CDP did not become ready")
        self.ws = SimpleWS(ws_url)
        self._cdp("Page.enable", {})
        if not custom_ua:
            try:
                self._cdp("Emulation.setUserAgentOverride", {
                    "userAgent": ua,
                    "acceptLanguage": "en-US,en;q=0.9",
                    "platform": "Win32",
                }, timeout=5)
            except Exception:
                pass
        else:
            try:
                self._cdp("Emulation.setUserAgentOverride", {
                    "userAgent": ua,
                    "acceptLanguage": "en-US,en;q=0.9",
                    "platform": "Linux armv8l",
                }, timeout=5)
            except Exception:
                pass
        try:
            stealth_js = (
                "Object.defineProperty(navigator, 'webdriver', {get: () => undefined});"
                "window.chrome = window.chrome || { runtime: {}, app: {}, loadTimes: () => ({}), csi: () => ({}) };"
                "Object.defineProperty(navigator, 'languages', {get: () => ['en-US', 'en']});"
                "Object.defineProperty(navigator, 'plugins', {get: () => [1, 2, 3, 4, 5]});"
                "if (navigator.permissions && navigator.permissions.query) {"
                "  const oq = navigator.permissions.query.bind(navigator.permissions);"
                "  navigator.permissions.query = (p) => (p && p.name === 'notifications') ? Promise.resolve({state: Notification.permission}) : oq(p);"
                "}"
            )
            self._cdp("Page.addScriptToEvaluateOnNewDocument", {"source": stealth_js})
        except Exception:
            pass
        try:
            self._cdp("Browser.setDownloadBehavior", {"behavior": "deny", "eventsEnabled": True})
        except Exception:
            pass
        self._cdp("Emulation.setDeviceMetricsOverride", {
            "width": self.vw, "height": 720, "deviceScaleFactor": 1, "mobile": False
        })

    def _reset(self):
        if self.ws:
            try:
                self.ws.close()
            except Exception:
                pass
            self.ws = None
        if self.proc:
            try:
                self.proc.kill()
                self.proc.wait(timeout=2)
            except Exception:
                pass
            self.proc = None

    def _cdp(self, method: str, params: dict, timeout: float = 12.0) -> dict:
        self.msg_id += 1
        mid = self.msg_id
        self.ws.sock.settimeout(timeout)
        self.ws.send_text(json.dumps({"id": mid, "method": method, "params": params}))
        while True:
            raw = self.ws.recv_text()
            msg = json.loads(raw)
            if "method" in msg:
                self._on_cdp_event(msg)
                continue
            if msg.get("id") == mid:
                if "error" in msg:
                    raise RuntimeError(str(msg["error"]))
                return msg.get("result", {})

    def _on_cdp_event(self, msg: dict):
        meth = msg.get("method", "")
        params = msg.get("params") or {}
        if meth in ("Page.downloadWillBegin", "Browser.downloadWillBegin"):
            u = str(params.get("url", ""))
            fn = str(params.get("suggestedFilename", ""))
            if u:
                self.pending_dl = (u, fn)

    def _drain_events(self, wait_sec: float = 0.25):
        if not self.ws:
            return
        end_t = time.time() + wait_sec
        while time.time() < end_t:
            rem = max(0.02, end_t - time.time())
            self.ws.sock.settimeout(rem)
            try:
                raw = self.ws.recv_text()
                msg = json.loads(raw)
                if "method" in msg:
                    self._on_cdp_event(msg)
            except Exception:
                break

    def _capture_nweb(self, vw: int) -> bytes:
        # Ensure CSS @font-face webfonts have finished loading before capturing
        try:
            self._cdp("Runtime.evaluate", {
                "expression": "(async () => { if (document.fonts && document.fonts.ready) await document.fonts.ready; return true; })()",
                "awaitPromise": True
            }, timeout=1.2)
        except Exception:
            pass
        # Query page metrics + interactive elements across document and Shadow DOM roots
        js = r"""(() => {
          const sx = window.scrollX || 0, sy = window.scrollY || 0;
          const docH = Math.min(1800, Math.max(document.documentElement.scrollHeight || 720, document.body ? document.body.scrollHeight : 720, 600));
          const hits = [];
          const seen = new Set();
          const SEL = 'a[href], button, input:not([type=hidden]), textarea, select, [role=button], [role=link], [type=submit]';
          const collect = (root) => {
            if (!root || hits.length >= 120) return;
            try {
              const els = root.querySelectorAll(SEL);
              for (const el of els) {
                if (hits.length >= 120) break;
                const st = window.getComputedStyle(el);
                if (!st || st.display === 'none' || st.visibility === 'hidden' || parseFloat(st.opacity) === 0) continue;
                const r = el.getBoundingClientRect();
                const x = Math.round(r.left + sx), y = Math.round(r.top + sy);
                const w = Math.round(r.width), h = Math.round(r.height);
                if (w < 6 || h < 6 || y > docH || y + h < 0 || x >= 1200 || x + w <= 0) continue;
                const tag = el.tagName.toLowerCase();
                const tp = (el.getAttribute('type') || '').toLowerCase();
                let kind = 1;
                if ((tag === 'input' && tp !== 'submit' && tp !== 'button') || tag === 'textarea') kind = 2;
                else if (tag === 'button' || tp === 'submit' || el.getAttribute('role') === 'button') kind = 3;
                const href = el.href || el.getAttribute('href') || '';
                const label = (el.innerText || el.value || el.placeholder || el.getAttribute('aria-label') || '').replace(/\s+/g, ' ').trim().slice(0, 80);
                const key = `${x},${y},${w},${h}`;
                if (!seen.has(key)) {
                  seen.add(key);
                  hits.push({x, y, w, h, kind, label, href: String(href).slice(0, 240)});
                }
              }
              const all = root.querySelectorAll('*');
              for (const node of all) {
                if (hits.length >= 120) break;
                if (node.shadowRoot) collect(node.shadowRoot);
              }
            } catch (e) {}
          };
          collect(document);
          let ae = document.activeElement;
          while (ae && ae.shadowRoot && ae.shadowRoot.activeElement) {
            ae = ae.shadowRoot.activeElement;
          }
          let isInput = false, activeVal = '';
          if (ae) {
            const at = ae.tagName.toLowerCase();
            const atp = (ae.getAttribute('type') || '').toLowerCase();
            if ((at === 'input' && atp !== 'submit' && atp !== 'button') || at === 'textarea') {
              isInput = true;
              activeVal = String(ae.value || '');
            }
          }
          return {
            title: String(document.title || 'Nova Chrome').slice(0, 90),
            url: String(window.location.href || '').slice(0, 300),
            w: document.documentElement.clientWidth || 928,
            h: docH,
            isInput,
            activeVal: activeVal.slice(0, 120),
            hits
          };
        })()"""
        ev = self._cdp("Runtime.evaluate", {"expression": js, "returnByValue": True}, timeout=8)
        info = ev.get("result", {}).get("value") or {}
        page_w = max(320, min(1024, int(info.get("w", vw))))
        page_h = max(480, min(2400, int(info.get("h", 720))))

        tiles = []
        try:
            from PIL import Image  # native Windows Pillow
            rw, rh = page_w, min(1440, page_h)
            self._cdp("Runtime.evaluate", {"expression": "window.scrollTo(0, 0)"})
            time.sleep(0.06)
            s0 = self._cdp("Page.captureScreenshot", {"format": "jpeg", "quality": 85}, timeout=12)
            im0 = Image.open(io.BytesIO(base64.b64decode(s0["data"]))).convert("RGB")
            rw = im0.width
            slices = [(0, im0)]
            if rh > im0.height:
                off = im0.height
                self._cdp("Runtime.evaluate", {"expression": f"window.scrollTo(0, {off})"})
                time.sleep(0.06)
                sy2 = int(self._cdp("Runtime.evaluate", {"expression": "window.scrollY || 0", "returnByValue": True}).get("result", {}).get("value") or 0)
                s1 = self._cdp("Page.captureScreenshot", {"format": "jpeg", "quality": 85}, timeout=12)
                im1 = Image.open(io.BytesIO(base64.b64decode(s1["data"]))).convert("RGB")
                self._cdp("Runtime.evaluate", {"expression": "window.scrollTo(0, 0)"})
                if sy2 > 0:
                    slices.append((sy2, im1))
            full_h = max(y0 + im_i.height for y0, im_i in slices)
            canvas = Image.new("RGB", (rw, full_h), (255, 255, 255))
            for y0, im_i in slices:
                canvas.paste(im_i, (0, y0))
            rh = full_h
            for ty in range(0, rh, 400):
                bh = min(400, rh - ty)
                b = io.BytesIO()
                canvas.crop((0, ty, rw, ty + bh)).save(b, "JPEG", quality=84)
                tiles.append((ty, bh, b.getvalue()))
        except Exception:
            rw, rh = page_w, 720
            self._cdp("Runtime.evaluate", {"expression": "window.scrollTo(0, 0)"})
            shot = self._cdp("Page.captureScreenshot", {"format": "jpeg", "quality": 84}, timeout=12)
            tiles.append((0, 720, base64.b64decode(shot["data"])))

        tcnt = len(tiles)
        tiles_blob = b"".join(struct.pack("<III", ty, bh, len(jb)) + jb for ty, bh, jb in tiles)

        title_b = (info.get("title") or "Nova Chrome").encode("utf-8", "ignore")[:90]
        url_b = (info.get("url") or "").encode("utf-8", "ignore")[:300]
        aval_b = (info.get("activeVal") or "").encode("utf-8", "ignore")[:120]
        hits = info.get("hits") or []

        out = bytearray()
        out += struct.pack("<4sIIIIHHI", b"NWEB", rw, rh, len(title_b), len(url_b),
                           1 if info.get("isInput") else 0, 0, len(aval_b))
        out += title_b + url_b + aval_b
        out += struct.pack("<I", len(hits))
        for h in hits:
            lb = str(h.get("label", "")).encode("utf-8", "ignore")[:80]
            hb = str(h.get("href", "")).encode("utf-8", "ignore")[:240]
            out += struct.pack("<iiiiHHI",
                               int(h.get("x", 0)), int(h.get("y", 0)),
                               int(h.get("w", 0)), int(h.get("h", 0)),
                               int(h.get("kind", 1)), len(lb), len(hb))
            out += lb + hb
        out += struct.pack("<I", tcnt) + tiles_blob
        return bytes(out)

    def _pack_nwdl(self, dl_url: str, filename: str) -> bytes:
        fn = (filename or "download.bin").encode("utf-8", "ignore")[:180]
        ub = (dl_url or "").encode("utf-8", "ignore")[:800]
        return b"NWDL" + struct.pack("<II", len(fn), len(ub)) + fn + ub

    def open_url(self, url: str, vw: int = 928, ua: str = "", nocache: bool = False, throttle: str = "none") -> bytes:
        self._busy_nav = True
        self._frame_ts = 0.0
        self._frame_jpg = b""
        try:
          with self.lock:
            self.vw = max(400, min(1024, int(vw)))
            self._ensure(ua)
            self.pending_dl = None
            self._cdp("Network.enable", {})
            self._cdp("Network.setCacheDisabled", {"cacheDisabled": bool(nocache)})
            if ua:
                ua_params = {"userAgent": ua, "acceptLanguage": "en-US,en;q=0.9"}
                if "Android" in ua or "TV" in ua or "SHIELD" in ua:
                    ua_params["platform"] = "Linux armv8l"
                self._cdp("Emulation.setUserAgentOverride", ua_params)
            else:
                self._cdp("Emulation.setUserAgentOverride", {
                    "userAgent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
                    "platform": "Win32"
                })
            if throttle == "fast3g":
                self._cdp("Network.emulateNetworkConditions", {
                    "offline": False, "latency": 150, "downloadThroughput": 187500, "uploadThroughput": 84375
                })
            elif throttle == "slow3g":
                self._cdp("Network.emulateNetworkConditions", {
                    "offline": False, "latency": 400, "downloadThroughput": 50000, "uploadThroughput": 25000
                })
            else:
                self._cdp("Network.emulateNetworkConditions", {
                    "offline": False, "latency": 0, "downloadThroughput": -1, "uploadThroughput": -1
                })
            self._cdp("Emulation.setDeviceMetricsOverride", {
                "width": self.vw, "height": 720, "deviceScaleFactor": 1, "mobile": False
            })
            try:
                self._cdp("Page.stopLoading", {}, timeout=2)
            except Exception:
                pass
            self._cdp("Page.navigate", {"url": url}, timeout=20)
            self._drain_events(0.35)
            if self.pending_dl:
                du, dfn = self.pending_dl
                self.pending_dl = None
                return self._pack_nwdl(du, dfn)
            for _ in range(20):
                time.sleep(0.12)
                if self.pending_dl:
                    du, dfn = self.pending_dl
                    self.pending_dl = None
                    return self._pack_nwdl(du, dfn)
                rs = self._cdp("Runtime.evaluate", {"expression": "document.readyState", "returnByValue": True})
                if rs.get("result", {}).get("value") == "complete":
                    break
            # Allow JS/Shadow-DOM SPAs (archive.org, YouTube, GitHub, search) time to hydrate
            last_len = -1
            for wi in range(10):
                time.sleep(0.18)
                self._drain_events(0.05)
                if self.pending_dl:
                    du, dfn = self.pending_dl
                    self.pending_dl = None
                    return self._pack_nwdl(du, dfn)
                try:
                    tlen = int(self._cdp("Runtime.evaluate", {
                        "expression": "(document.body && document.body.innerText ? document.body.innerText.trim().length : 0) + (document.documentElement ? document.documentElement.scrollHeight : 0)",
                        "returnByValue": True
                    }, timeout=3).get("result", {}).get("value") or 0)
                    if wi >= 2 and tlen > 650 and tlen == last_len:
                        break
                    last_len = tlen
                except Exception:
                    pass
            return self._capture_nweb(self.vw)
        finally:
          self._busy_nav = False

    def click(self, x: int, y: int, vw: int = 928) -> bytes:
        with self.lock:
            self.vw = max(400, min(1024, int(vw)))
            self._ensure(self.cur_ua)
            self.pending_dl = None
            # Keep y within 720 viewport by temporarily scrolling if needed
            self._cdp("Runtime.evaluate", {"expression": f"window.scrollTo(0, {max(0, y - 240)})"})
            time.sleep(0.05)
            sy = self._cdp("Runtime.evaluate", {"expression": "window.scrollY || 0", "returnByValue": True}).get("result", {}).get("value") or 0
            vy = max(1, min(710, int(y - int(sy))))
            vx = max(1, min(self.vw - 1, int(x)))
            old_url = self._cdp("Runtime.evaluate", {"expression": "location.href", "returnByValue": True}).get("result", {}).get("value")
            self._cdp("Input.dispatchMouseEvent", {"type": "mouseMoved", "x": vx, "y": vy, "button": "none"})
            self._cdp("Input.dispatchMouseEvent", {"type": "mousePressed", "x": vx, "y": vy, "button": "left", "clickCount": 1})
            self._cdp("Input.dispatchMouseEvent", {"type": "mouseReleased", "x": vx, "y": vy, "button": "left", "clickCount": 1})
            self._drain_events(0.55)
            if self.pending_dl:
                du, dfn = self.pending_dl
                self.pending_dl = None
                return self._pack_nwdl(du, dfn)
            new_url = self._cdp("Runtime.evaluate", {"expression": "location.href", "returnByValue": True}).get("result", {}).get("value")
            if new_url != old_url:
                for _ in range(15):
                    if self.pending_dl:
                        du, dfn = self.pending_dl
                        self.pending_dl = None
                        return self._pack_nwdl(du, dfn)
                    rs = self._cdp("Runtime.evaluate", {"expression": "document.readyState", "returnByValue": True}).get("result", {}).get("value")
                    if rs == "complete":
                        break
                    time.sleep(0.12)
                time.sleep(0.25)
            self._cdp("Runtime.evaluate", {"expression": "window.scrollTo(0, 0)"})
            return self._capture_nweb(self.vw)

    def send_key(self, key: str, vw: int = 928) -> bytes:
        with self.lock:
            self.vw = max(400, min(1024, int(vw)))
            self._ensure(self.cur_ua)
            kmap = {
                "Enter": ("Enter", 13), "Escape": ("Escape", 27), "Back": ("Escape", 27),
                "ArrowUp": ("ArrowUp", 38), "ArrowDown": ("ArrowDown", 40),
                "ArrowLeft": ("ArrowLeft", 37), "ArrowRight": ("ArrowRight", 39),
            }
            kname, kcode = kmap.get(key, (key, 0))
            self._cdp("Input.dispatchKeyEvent", {"type": "keyDown", "key": kname, "code": kname, "windowsVirtualKeyCode": kcode})
            self._cdp("Input.dispatchKeyEvent", {"type": "keyUp", "key": kname, "code": kname, "windowsVirtualKeyCode": kcode})
            time.sleep(0.45)
            return self._capture_nweb(self.vw)

    def type_text(self, text: str, submit: bool = False, vw: int = 928) -> bytes:
        with self.lock:
            self.vw = max(400, min(1024, int(vw)))
            self._ensure(self.cur_ua)
            js_set = (
                "(() => { let el = document.activeElement; "
                "while (el && el.shadowRoot && el.shadowRoot.activeElement) el = el.shadowRoot.activeElement; "
                "if (!el) return false; "
                "const proto = (el.tagName === 'TEXTAREA') ? HTMLTextAreaElement.prototype : HTMLInputElement.prototype; "
                "const desc = Object.getOwnPropertyDescriptor(proto, 'value'); "
                f"if (desc && desc.set) desc.set.call(el, {json.dumps(text)}); else el.value = {json.dumps(text)}; "
                "el.dispatchEvent(new Event('input', {bubbles:true, composed:true})); "
                "el.dispatchEvent(new Event('change', {bubbles:true, composed:true})); "
                "return true; })()"
            )
            self._cdp("Runtime.evaluate", {"expression": js_set})
            if submit:
                self._cdp("Input.dispatchKeyEvent", {"type": "keyDown", "key": "Enter", "code": "Enter", "windowsVirtualKeyCode": 13, "nativeVirtualKeyCode": 13})
                self._cdp("Input.dispatchKeyEvent", {"type": "keyUp", "key": "Enter", "code": "Enter", "windowsVirtualKeyCode": 13, "nativeVirtualKeyCode": 13})
                time.sleep(0.9)
            return self._capture_nweb(self.vw)

    def _bg_capture_loop(self, vw: int):
        from PIL import Image
        while self.ws is not None and (time.time() - self._frame_ts) < 5.0:
            if self._busy_nav:
                time.sleep(0.05)
                continue
            try:
                with self.lock:
                    if self.ws is None:
                        break
                    shot = self._cdp("Page.captureScreenshot", {"format": "jpeg", "quality": 42}, timeout=4)
                    b64 = shot.get("data", "")
                    if b64:
                        raw = base64.b64decode(b64)
                        im = Image.open(io.BytesIO(raw)).convert("RGB")
                        tw = max(320, min(self.vw, int(vw)))
                        th = max(200, int(im.height * tw / max(1, im.width)))
                        im = im.resize((tw, th), Image.Resampling.BILINEAR)
                        buf = io.BytesIO()
                        im.save(buf, format="JPEG", quality=48)
                        self._frame_jpg = buf.getvalue()
            except Exception:
                time.sleep(0.05)
            time.sleep(0.015)
        self._frame_thread = None

    def get_yt_pcm(self, secs: int = 4) -> bytes:
        with self.lock:
            if self.ws is None:
                return b""
            res = self._cdp(
                "Runtime.evaluate",
                {
                    "expression": "(() => { const v=document.querySelector('video'); const u=location.href; const m=u.match(/[?&]v=([A-Za-z0-9_-]{6,})/); return {vid: m?m[1]:'', t: (v && !v.paused && v.readyState >= 2) ? Math.floor(v.currentTime) : -1}; })()",
                    "returnByValue": True,
                },
                timeout=2,
            )
        val = res.get("result", {}).get("value") or {}
        vid = val.get("vid", "")
        t = int(val.get("t", -1))
        if not vid or t < 0:
            return b""
        # Prefetch next slice in background so audio never stalls
        nxt = t + secs
        threading.Thread(target=extract_pcm_slice, args=(vid, nxt, secs), daemon=True).start()
        return extract_pcm_slice(vid, t, secs)

    def capture_frame_jpg(self, vw: int = 464) -> bytes:
        self._frame_ts = time.time()
        if self._frame_thread is None or not self._frame_thread.is_alive():
            with self.lock:
                self._ensure(self.cur_ua)
            t = threading.Thread(target=self._bg_capture_loop, args=(vw,), daemon=True)
            self._frame_thread = t
            t.start()
            for _ in range(80):
                if self._frame_jpg:
                    break
                time.sleep(0.05)
        return self._frame_jpg

    def go_hist(self, delta: int, vw: int = 928) -> bytes:
        with self.lock:
            self.vw = max(400, min(1024, int(vw)))
            self._ensure(self.cur_ua)
            self._cdp("Runtime.evaluate", {"expression": f"history.go({int(delta)})"})
            time.sleep(0.8)
            return self._capture_nweb(self.vw)


_CDP = CdpBrowser()


class RelayHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        pr = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(pr.query)
        vid = qs.get("v", ["aqz-KE-bpKQ"])[0]

        if pr.path == "/health":
            body = json.dumps({
                "ok": True,
                "service": "NovaOS Media & Browser Relay 8095",
                "cdp_browser": bool(_find_browser_exe()),
                "fps": 20
            }).encode()
            self._send(200, "application/json", body)
            return

        if pr.path == "/yt_init":
            info = resolve_yt_source(vid)
            meta = {
                "ok": bool(info.get("url")),
                "video_id": info.get("vid", vid),
                "dur": info.get("dur", 180),
                "title": info.get("title", ""),
                "author": info.get("author", ""),
                "fps": int(qs.get("fps", ["20"])[0])
            }
            self._send(200, "application/json", json.dumps(meta).encode())
            return

        if pr.path == "/yt_pack":
            start = int(qs.get("start", ["0"])[0])
            count = int(qs.get("count", ["140"])[0])
            fps = int(qs.get("fps", ["20"])[0])
            w = int(qs.get("w", ["640"])[0])
            h = int(qs.get("h", ["360"])[0])
            blob = extract_chunk_nvfr(vid, start=start, count=count, fps=fps, w=w, h=h)
            if not blob:
                self.send_error(500, "Failed to pack video frames")
                return
            self._send(200, "application/octet-stream", blob)
            return

        if pr.path == "/yt_pcm":
            start_sec = int(qs.get("start_sec", ["0"])[0])
            secs = int(qs.get("secs", ["8"])[0])
            seg = extract_pcm_slice(vid, start_sec=start_sec, secs=secs)
            if not seg:
                self.send_error(404, "No PCM available")
                return
            self._send(200, "application/octet-stream", seg)
            return

        if pr.path == "/dl_stream":
            target = qs.get("url", [""])[0]
            if not target.startswith(("http://", "https://")):
                self.send_error(400, "Invalid download URL")
                return
            try:
                import http.cookiejar, ssl
                cj = http.cookiejar.CookieJar()
                ctx = ssl._create_unverified_context()
                opener = urllib.request.build_opener(
                    urllib.request.HTTPCookieProcessor(cj),
                    urllib.request.HTTPSHandler(context=ctx),
                )
                req = urllib.request.Request(
                    target,
                    headers={
                        "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
                        "Accept": "*/*",
                        "Accept-Encoding": "identity",
                    },
                )
                with opener.open(req, timeout=60) as resp:
                    final_url = resp.geturl() or target
                    cd = resp.headers.get("Content-Disposition", "") or ""
                    fn = ""
                    m = re.search(r'filename\*?=(?:UTF-8\'\')?"?([^";\r\n]+)', cd, re.I)
                    if m:
                        fn = urllib.parse.unquote(m.group(1).strip())
                    if not fn:
                        tail = urllib.parse.urlparse(final_url).path.rstrip("/").split("/")[-1]
                        fn = urllib.parse.unquote(tail) if tail else "download.bin"
                    clen = resp.headers.get("Content-Length", "")
                    ct = resp.headers.get("Content-Type", "application/octet-stream")
                    self.send_response(200)
                    self.send_header("Content-Type", ct)
                    self.send_header("X-Nova-Filename", fn[:120])
                    if clen and clen.isdigit():
                        self.send_header("Content-Length", clen)
                    self.end_headers()
                    while True:
                        chunk = resp.read(262144)
                        if not chunk:
                            break
                        self.wfile.write(chunk)
            except Exception as e:
                try:
                    self.send_error(502, str(e)[:120])
                except Exception:
                    pass
            return

        if pr.path == "/web_open":
            target = qs.get("url", ["https://example.com/"])[0]
            vw = int(qs.get("w", ["928"])[0])
            ua = qs.get("ua", [""])[0]
            nocache = qs.get("nocache", ["0"])[0] == "1"
            throttle = qs.get("throttle", ["none"])[0]
            for attempt in range(2):
                try:
                    blob = _CDP.open_url(target, vw=vw, ua=ua, nocache=nocache, throttle=throttle)
                    self._send(200, "application/octet-stream", blob)
                    return
                except Exception as e:
                    with _CDP.lock:
                        _CDP._reset()
                    if attempt == 1:
                        self.send_error(502, str(e))
            return

        if pr.path == "/web_frame":
            vw = int(qs.get("w", ["928"])[0])
            try:
                jpg = _CDP.capture_frame_jpg(vw=vw)
                if jpg:
                    self._send(200, "image/jpeg", jpg)
                else:
                    self.send_error(502, "Empty frame")
            except Exception as e:
                self.send_error(502, str(e))
            return

        if pr.path == "/web_yt_pcm":
            secs = max(1, min(8, int(qs.get("secs", ["4"])[0])))
            try:
                pcm = _CDP.get_yt_pcm(secs=secs)
                if pcm:
                    self._send(200, "application/octet-stream", pcm)
                else:
                    self._send(204, "application/octet-stream", b"")
            except Exception:
                self._send(204, "application/octet-stream", b"")
            return

        if pr.path == "/web_key":
            key = qs.get("key", ["Enter"])[0]
            vw = int(qs.get("w", ["928"])[0])
            try:
                blob = _CDP.send_key(key, vw=vw)
                self._send(200, "application/octet-stream", blob)
            except Exception as e:
                self.send_error(502, str(e))
            return

        if pr.path == "/web_click":
            x = int(qs.get("x", ["0"])[0])
            y = int(qs.get("y", ["0"])[0])
            vw = int(qs.get("w", ["928"])[0])
            for attempt in range(2):
                try:
                    blob = _CDP.click(x, y, vw=vw)
                    self._send(200, "application/octet-stream", blob)
                    return
                except Exception as e:
                    with _CDP.lock:
                        _CDP._reset()
                    if attempt == 1:
                        self.send_error(502, str(e))
            return
            return

        if pr.path == "/web_type":
            txt = qs.get("text", [""])[0]
            sub = qs.get("submit", ["0"])[0] == "1"
            vw = int(qs.get("w", ["928"])[0])
            try:
                blob = _CDP.type_text(txt, submit=sub, vw=vw)
                self._send(200, "application/octet-stream", blob)
            except Exception as e:
                self.send_error(502, str(e))
            return

        if pr.path == "/web_back":
            vw = int(qs.get("w", ["928"])[0])
            try:
                blob = _CDP.go_hist(-1, vw=vw)
                self._send(200, "application/octet-stream", blob)
            except Exception as e:
                self.send_error(502, str(e))
            return

        rel = pr.path.lstrip("/")
        if rel == "catalog27500.json":
            rel = "catalog.json"
        if rel and ".." not in rel:
            repo_cache = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "release_27500", "repo_cache")
            local_cand = os.path.join(repo_cache, rel.replace("/", os.sep))
            data = b""
            if os.path.isfile(local_cand):
                with open(local_cand, "rb") as f:
                    data = f.read()
            if not data:
                for base_dir in ("/var/tmp/nosp_repo_27500_p2", "/tmp/nosp_repo_27500_p2", "/tmp/nosp_repo_27500_out", "/tmp/nosp_repo_27500"):
                    cand = f"{base_dir}/{rel}"
                    if USE_WSL:
                        r = _run_tool(["cat", cand], timeout=15)
                        data = r.stdout if r.returncode == 0 else b""
                    elif os.path.exists(cand):
                        with open(cand, "rb") as f:
                            data = f.read()
                    if data:
                        break
            if not data:
                try:
                    req = urllib.request.Request(
                        f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/{rel}",
                        headers={"User-Agent": "NovaOS-Relay/1.0"},
                    )
                    with urllib.request.urlopen(req, timeout=8) as resp:
                        if resp.status == 200:
                            data = resp.read()
                except Exception:
                    data = b""
            if data:
                ct = "application/json" if rel.endswith(".json") else "application/octet-stream"
                self._send(200, ct, data)
                return
        self.send_error(404)

    def do_POST(self):
        pr = urllib.parse.urlparse(self.path)
        if pr.path == "/feedback":
            clen = int(self.headers.get("Content-Length", "0") or 0)
            raw = self.rfile.read(min(clen, 16384)).decode("utf-8", "ignore")
            build, user, msg = "unknown", "User", ""
            try:
                d = json.loads(raw) if raw.strip().startswith("{") else {}
                build = str(d.get("build", "unknown"))
                user = str(d.get("user", "User"))
                msg = str(d.get("message", ""))
            except Exception:
                msg = raw
            if msg.strip():
                ts = time.strftime("%Y-%m-%d %H:%M:%S")
                print(f"[{ts}] ({build} / {user}) User message: {msg.strip()}", flush=True)
                log_p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "novaos_feedback.log")
                with open(log_p, "a", encoding="utf-8") as f:
                    f.write(f"[{ts}] build={build} user={user} | User message: {msg.strip()}\n")
            self._send(200, "application/json", json.dumps({"ok": True}).encode())
            return
        self.send_error(404)

    def _send(self, code: int, ct: str, body: bytes):
        self.send_response(code)
        self.send_header("Content-Type", ct)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    def _prewarm():
        try:
            with _CDP.lock:
                _CDP._ensure()
        except Exception:
            pass
    threading.Thread(target=_prewarm, daemon=True).start()
    srv = http.server.ThreadingHTTPServer(("0.0.0.0", 8095), RelayHandler)
    print(f"NovaOS Media & Web Relay listening on http://0.0.0.0:8095 (USE_WSL={USE_WSL}, browser={_find_browser_exe()})")
    srv.serve_forever()
