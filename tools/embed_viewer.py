#!/usr/bin/env python3
"""
Puts viewer/viewer.html into src/viewer_html.hpp, so that lattice_sim carries the viewer page inside it.
Run this after changing viewer/viewer.html, then build again:

    python3 tools/embed_viewer.py

(To try a changed page without building: lattice_sim --n 1000 --view-template viewer/viewer.html)
"""
import os

here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, "..", "viewer", "viewer.html")
dst = os.path.join(here, "..", "src", "viewer_html.hpp")
text = open(src, encoding="utf-8").read()
assert ')LSV"' not in text
assert "/*RUN_DATA*/" in text, "the page must contain /*RUN_DATA*/ where the run goes"
parts, cur = [], ""
for line in text.splitlines(keepends=True):            # pieces of a few thousand characters: every compiler takes them
    if len(cur) + len(line) > 8000:
        parts.append(cur)
        cur = ""
    cur += line
parts.append(cur)
with open(dst, "w", encoding="utf-8") as f:
    f.write("// made by tools/embed_viewer.py from viewer/viewer.html - do not edit, change that file instead\n")
    for p in parts:
        f.write('R"LSV(' + p + ')LSV"\n')
print(f"wrote {os.path.normpath(dst)} ({len(text)} characters in {len(parts)} pieces)")
