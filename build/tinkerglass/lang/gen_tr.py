#!/usr/bin/env python3
"""Make tr_pt.inc (the console's Portuguese text, for device/lib/ui/draw.c) from pt.tsv.
Usage: gen_tr.py pt.tsv out.inc   Fails on a malformed line, a duplicate with another text, or a character the
console font does not have (the font gets every character of pt.tsv: see 0002-ptbr-console.patch)."""
import sys

def c(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

src, out = sys.argv[1], sys.argv[2]
pairs: dict[str, str] = {}
for n, line in enumerate(open(src, encoding="utf-8"), 1):
    line = line.rstrip("\n")
    if not line or line.startswith("# ") and "\t" not in line:
        continue
    parts = line.split("\t")
    if len(parts) != 2 or not parts[0] or not parts[1]:
        sys.exit(f"{src}:{n}: want 'English<TAB>Portuguese'")
    en, pt = parts
    if pairs.get(en, pt) != pt:
        sys.exit(f"{src}:{n}: {en!r} has two translations")
    pairs[en] = pt
rows = sorted(pairs.items(), key=lambda kv: kv[0].encode())
with open(out, "w", encoding="utf-8") as f:
    f.write(f"/* made by gen_tr.py from pt.tsv: do not edit. {len(rows)} strings. */\n")
    f.write("static const char *const TR_PT[][2] = {\n")
    for en, pt in rows:
        f.write(f"    {{ {c(en)}, {c(pt)} }},\n")
    f.write("};\n")
print(f"tr_pt.inc: {len(rows)} strings")
