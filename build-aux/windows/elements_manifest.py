# Copyright 2026 The FaseCAD Team
# This file is part of FaseCAD.
"""elements.manifest for the installer (fasecad.iss): the SHA-256 and the path
of each file of a collection. python elements_manifest.py <elements> <output>"""
import hashlib
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
lines = []
for file in sorted(root.rglob('*')):
    if file.is_file():
        name = file.relative_to(root).as_posix().replace('/', chr(92))
        lines.append(hashlib.sha256(file.read_bytes()).hexdigest() + ' ' + name)
pathlib.Path(sys.argv[2]).write_text(chr(10).join(lines) + chr(10), encoding='utf-8-sig')
print(len(lines), 'files')
