#!/usr/bin/env python3
"""
Update README.md Support Lifecycle table with daily Green/Red support status badges
and document remaining days before Regular End of Support.
"""
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

GREEN_BADGE = "![Supported](https://img.shields.io/badge/Supported-16a34a)"
RED_BADGE = "![End of Support](https://img.shields.io/badge/End%20of%20Support-dc2626)"


def parse_eos_date(cell: str):
    cleaned = cell.replace("*", "").strip()
    return datetime.strptime(cleaned, "%b %d, %Y").date()


def update_readme(path: Path, today=None) -> bool:
    if today is None:
        today = datetime.now(timezone.utc).date()
    orig = path.read_text(encoding="utf-8")
    lines = orig.splitlines()
    out = []
    in_table = False

    for line in lines:
        if line.startswith("<!-- EOL-STATUS-DATE -->"):
            out.append(
                f"<!-- EOL-STATUS-DATE -->*Support status auto-updated daily (`{today.isoformat()}` UTC): "
                f"{GREEN_BADGE} Supported &nbsp;|&nbsp; {RED_BADGE} End of Support (Final Security Update released & App Shop closed)*"
            )
            continue

        if line.startswith("| Version | Name | Codename | Release Date | End of Support | Extended EOS"):
            in_table = True
            out.append("| Version | Name | Codename | Release Date | End of Support | Extended EOS | Status |")
            continue

        if in_table and line.startswith("| ---"):
            out.append("| --- | --- | --- | --- | --- | --- | --- |")
            continue

        if in_table:
            if not line.startswith("|"):
                in_table = False
                out.append(line)
                continue
            parts = [p.strip() for p in line.strip("|").split("|")]
            if len(parts) >= 6:
                ver, name, code, rel, eos, ext = parts[:6]
                try:
                    eos_dt = parse_eos_date(eos)
                    dleft = (eos_dt - today).days
                    if dleft >= 0:
                        status = f"{GREEN_BADGE} ({dleft}d left)"
                    else:
                        status = f"{RED_BADGE} (Ended)"
                except ValueError:
                    status = GREEN_BADGE
                out.append(f"| {ver} | {name} | {code} | {rel} | {eos} | {ext} | {status} |")
                continue

        out.append(line)

    new_text = "\n".join(out) + ("\n" if orig.endswith("\n") else "")
    if new_text != orig:
        path.write_text(new_text, encoding="utf-8")
        return True
    return False


if __name__ == "__main__":
    p = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent.parent / "README.md"
    dt = datetime.strptime(sys.argv[2], "%Y-%m-%d").date() if len(sys.argv) > 2 else None
    changed = update_readme(p, dt)
    print(f"[README-EOL] {'Updated' if changed else 'Unchanged'}: {p}")
