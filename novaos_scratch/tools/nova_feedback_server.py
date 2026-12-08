#!/usr/bin/env python3
"""
Nova OS PC Feedback Server (port 8096)
Receives revert feedback messages from Settings -> Advanced -> Revert to Older Versions,
prints `User message: <text>` cleanly to the PC console, and persists them to
`novaos_feedback.log` so developers can inspect user reasons and fix issues.
"""
import datetime
import http.server
import json
import os
import urllib.parse

LOG_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "novaos_feedback.log")


def record_feedback(build: str, user: str, message: str):
    ts = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    msg_clean = (message or "").strip()
    if not msg_clean:
        return
    print(f"[{ts}] ({build} / {user}) User message: {msg_clean}", flush=True)
    with open(LOG_PATH, "a", encoding="utf-8") as f:
        f.write(f"[{ts}] build={build} user={user} | User message: {msg_clean}\n")


class FeedbackHandler(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        pr = urllib.parse.urlparse(self.path)
        if pr.path != "/feedback":
            self.send_error(404)
            return
        clen = int(self.headers.get("Content-Length", "0") or 0)
        raw = self.rfile.read(min(clen, 16384)).decode("utf-8", "ignore")
        build = "unknown"
        user = "User"
        msg = ""
        try:
            data = json.loads(raw) if raw.strip().startswith("{") else {}
            build = str(data.get("build", "unknown"))
            user = str(data.get("user", "User"))
            msg = str(data.get("message", ""))
        except Exception:
            msg = raw
        record_feedback(build, user, msg)
        body = json.dumps({"ok": True, "user_message": msg}).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        pr = urllib.parse.urlparse(self.path)
        if pr.path == "/health":
            body = json.dumps({"ok": True, "service": "NovaOS Feedback Server 8096"}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if pr.path in ("/", "/feedback"):
            txt = ""
            if os.path.exists(LOG_PATH):
                with open(LOG_PATH, "r", encoding="utf-8", errors="ignore") as f:
                    txt = f.read()
            if not txt:
                txt = "No user feedback messages received yet.\n"
            body = txt.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        self.send_error(404)

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    srv = http.server.ThreadingHTTPServer(("0.0.0.0", 8096), FeedbackHandler)
    print("NovaOS Feedback Server listening on http://0.0.0.0:8096 (User message: ...)", flush=True)
    srv.serve_forever()
