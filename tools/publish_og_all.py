#!/usr/bin/env python3
"""
Build all 22 OG-ISO-based Notification / .1 EOL / .2 Prep builds sequentially
(one OG ISO cached at a time), upload ISOs to GitHub Releases directly via
GitHub REST API (zero Go/gh.exe memory overhead), and stage all 22 novaos-*.bin
kernels in /var/tmp/og_patched_kernels for nosp-repo-27500.
"""
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_og_isos as pmod

REPO = "aidaninvents/Nova-OS"
REL_DIR = pmod.ROOT / "release_27500"
REL_DIR.mkdir(parents=True, exist_ok=True)


def get_token() -> str:
    tok = os.environ.get("GH_TOKEN", "").strip()
    if tok:
        return tok
    raise RuntimeError("GH_TOKEN environment variable not set")


def gh_api(method: str, url: str, token: str, body=None, content_type="application/json"):
    headers = {
        "Authorization": f"Bearer {token}",
        "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28",
        "User-Agent": "NovaOS-OG-Publisher",
    }
    data = None
    if body is not None:
        if isinstance(body, (bytes, bytearray)):
            data = bytes(body)
            headers["Content-Type"] = content_type
            headers["Content-Length"] = str(len(data))
        else:
            data = json.dumps(body).encode("utf-8")
            headers["Content-Type"] = content_type
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=180) as resp:
            raw = resp.read()
            return resp.status, json.loads(raw.decode("utf-8")) if raw else {}
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            err = json.loads(raw.decode("utf-8"))
        except Exception:
            err = raw.decode("utf-8", errors="ignore")
        return e.code, err


def ensure_release(tag: str, title: str, notes: str, token: str) -> dict:
    st, rel = gh_api("GET", f"https://api.github.com/repos/{REPO}/releases/tags/{tag}", token)
    if st == 200:
        return rel
    st, rel = gh_api(
        "POST",
        f"https://api.github.com/repos/{REPO}/releases",
        token,
        body={
            "tag_name": tag,
            "target_commitish": "BETA-and-1x",
            "name": title,
            "body": notes,
            "draft": False,
            "prerelease": False,
        },
    )
    assert st in (200, 201), f"Create release {tag} failed ({st}): {rel}"
    print(f"  [GH] Created release {tag}")
    return rel


def upload_asset(rel: dict, asset_name: str, iso_path: Path, token: str):
    # Delete existing asset with same name if present
    for a in rel.get("assets", []):
        if a.get("name") == asset_name:
            st, _ = gh_api("DELETE", f"https://api.github.com/repos/{REPO}/releases/assets/{a['id']}", token)
            assert st in (200, 204), f"Delete existing asset {asset_name} failed: {st}"
            break
    up_base = rel["upload_url"].split("{")[0]
    up_url = f"{up_base}?name={urllib.parse.quote(asset_name)}"
    st, res = gh_api("POST", up_url, token, body=iso_path.read_bytes(), content_type="application/octet-stream")
    assert st in (200, 201), f"Upload asset {asset_name} failed ({st}): {res}"
    print(f"  [GH] Uploaded {asset_name} -> {rel['tag_name']} ({iso_path.stat().st_size // 1024} KiB)")


def upload_to_release(ver_key: str, spec: dict, iso_path: Path, token: str):
    is_dot = ver_key.endswith(".1") or ver_key.endswith(".2")
    if is_dot:
        rel_tag = f"NovaOS_{ver_key}_Release"
        kind = "Prepared Pre-EOL Security/Bugfix" if ver_key.endswith(".2") else "EOL Security Update (Update + Notifications)"
        title = f"NovaOS {ver_key} ({kind})"
        notes = (
            f"Built directly from official OG `{spec['og_tag']}` `NovaOS-Installer.iso` with `og_ext.asm`.\n"
            f"- Preserves 100% authentic OG UI, bootloader, fonts, and apps\n"
            f"- Adds **Notifications** (`notify` command, Alert bell, Toast popup, CMOS RTC 7-day EOL check) + **Update UI** (`update` command / header button)\n"
            f"- End-of-Support App Shop closed by default (`open \"appshop.nosp\" - revive` in Console restores App Shop)\n"
        )
        rel = ensure_release(rel_tag, title, notes, token)
        upload_asset(rel, "NovaOS-Installer.iso", iso_path, token)
    else:
        rel_tag = spec["og_tag"]
        st, rel = gh_api("GET", f"https://api.github.com/repos/{REPO}/releases/tags/{rel_tag}", token)
        assert st == 200, f"OG release {rel_tag} not found ({st})"
        upload_asset(rel, f"NovaOS-{ver_key}-Notifications.iso", iso_path, token)

    if ver_key in ("1.00.0000.1", "1.01.0000.1"):
        (REL_DIR / f"NovaOS-{ver_key}.iso").write_bytes(iso_path.read_bytes())


def main():
    token = get_token()
    st, u = gh_api("GET", f"https://api.github.com/repos/{REPO}", token)
    assert st == 200, f"GitHub API check failed ({st}): {u}"
    print(f"[GH] Connected via REST API ({u.get('full_name')}).")

    cache = Path("/var/tmp/og_iso_cache")
    out_iso_dir = Path("/var/tmp/og_patched_isos")
    out_krn_dir = Path("/var/tmp/og_patched_kernels")
    cache.mkdir(parents=True, exist_ok=True)
    out_iso_dir.mkdir(parents=True, exist_ok=True)
    out_krn_dir.mkdir(parents=True, exist_ok=True)

    by_tag = defaultdict(list)
    for ver_key, spec in pmod.TARGETS.items():
        by_tag[spec["og_tag"]].append((ver_key, spec))

    for og_tag, items in by_tag.items():
        for ver_key, spec in items:
            pmod.patch_one_target(ver_key, spec, cache, out_iso_dir, out_krn_dir)
            iso_path = out_iso_dir / f"NovaOS-{ver_key}.iso"
            upload_to_release(ver_key, spec, iso_path, token)
            if iso_path.exists():
                iso_path.unlink()
        og_iso = cache / f"{og_tag}.iso"
        if og_iso.exists():
            og_iso.unlink()

    print("\n[ALL DONE] Built & uploaded all 22 OG-based ISOs via REST API & staged 22 kernels!")


if __name__ == "__main__":
    main()
