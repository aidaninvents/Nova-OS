#!/usr/bin/env python3
"""
Push a live server broadcast notification from chat directly to the Nova OS
GitHub notification feed (branch nosp-repo-27500 -> notifications.json) so
every active Nova OS version (27500, 1.03.5000.1, etc.) pops it up live.

Usage:
  python3 send_notification.py "Title" "Message body" [--target all] [--type info] [--action update] [--label "Update Now?"]
"""
import argparse
import json
import shutil
import subprocess
import time
from pathlib import Path

REPO_URL = "https://github.com/aidaninvents/Nova-OS.git"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("title")
    ap.add_argument("message")
    ap.add_argument("--target", default="all")
    ap.add_argument("--type", default="info")
    ap.add_argument("--action", default="")
    ap.add_argument("--label", default="")
    ap.add_argument("--repo-dir", default="/tmp/nosp_repo_27500_push")
    args = ap.parse_args()

    work = Path(args.repo_dir)
    if (work / ".git").exists():
        subprocess.run(["git", "-C", str(work), "fetch", "origin", "nosp-repo-27500"], check=True)
        subprocess.run(["git", "-C", str(work), "checkout", "-B", "nosp-repo-27500", "origin/nosp-repo-27500"], check=True)
    else:
        if work.exists():
            shutil.rmtree(work)
        subprocess.run(["git", "clone", "--depth", "1", "--branch", "nosp-repo-27500", REPO_URL, str(work)], check=True)

    nf = work / "notifications.json"
    data = json.loads(nf.read_text(encoding="utf-8")) if nf.exists() else {"notifications": []}
    notifs = data.get("notifications", [])

    nid = f"chat-{int(time.time())}"
    entry = {
        "id": nid,
        "target": args.target,
        "type": args.type,
        "title": args.title,
        "message": args.message,
        "action": args.action,
        "action_label": args.label,
    }
    # Put newest broadcast at the top while retaining EOL/security items
    notifs = [entry] + notifs[:11]
    data["notifications"] = notifs
    data["server_time"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    nf.write_text(json.dumps(data, indent=2), encoding="utf-8")

    subprocess.run(["git", "-C", str(work), "add", "notifications.json"], check=True)
    subprocess.run(["git", "-C", str(work), "commit", "-m", f"Server notification: {args.title}"], check=True)
    env = dict(**__import__("os").environ)
    env["GIT_TERMINAL_PROMPT"] = "0"
    tok = env.get("GH_TOKEN", "").strip()
    if tok:
        askp = Path("/tmp/nova_askp.sh")
        askp.write_text(f"#!/bin/sh\nprintf '%s\\n' '{tok}'\n")
        askp.chmod(0o700)
        env["GIT_ASKPASS"] = str(askp)
        subprocess.run(["git", "-C", str(work), "remote", "set-url", "origin", "https://x-access-token@github.com/aidaninvents/Nova-OS.git"], check=True)
    subprocess.run(["git", "-C", str(work), "push", "origin", "nosp-repo-27500"], env=env, check=True)
    if tok:
        subprocess.run(["git", "-C", str(work), "remote", "set-url", "origin", REPO_URL], check=True)
        Path("/tmp/nova_askp.sh").unlink(missing_ok=True)
    print(f"[SENT] Pushed notification id={nid} -> {args.title}: {args.message}")


if __name__ == "__main__":
    main()
