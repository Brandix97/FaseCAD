#!/usr/bin/env python3
# Copyright 2026 The FaseCAD Team
# This file is part of FaseCAD.
#
# FaseCAD is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 2 of the License, or
# (at your option) any later version.
#
# FaseCAD is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with FaseCAD.  If not, see <http://www.gnu.org/licenses/>.
"""Build FaseCAD's icon themes, "fasecad" and "fasecad-dark", from ico/fasecad.

Run from the repository root:

    python3 misc/make_fasecad_icons.py

ico/fasecad/24 and ico/fasecad/16 hold the drawings, by hand: one of 24
and one of 16 pixels for each icon, in ink #15171A with red #FA130C. The
script writes, next to them:

    22/          the 24 pixel drawing without the outer pixel of its margin
    dark/        the same three for a dark window: light ink, a lighter red
    turned/      the icons that are another one turned or mirrored
    ../fasecad-icons.qrc   both themes, with the names of ALIASES

The themes inherit "qet" and "qet-dark" (misc/make_icon_themes.py): an
icon without a drawing here is taken from them. A size is served by the
drawing whose grid divides it, so that its lines stay sharp: 32 pixels by
the 16 pixel drawing doubled. "ribbon-<command>" is the icon of a command
in the command tabs. Running it twice changes nothing.
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICO = ROOT / "ico"
SRC = ICO / "fasecad"

INK, RED = "#15171A", "#FA130C"
DARK = {INK: "#E8EAED", RED: "#FF4A3F"}

# Another name for the same drawing
ALIASES = {
    "applications-development-translation": "translate",
    "autoconnect": "auto_conductor",
    "flip": "image-flip-vertical",
    "item-cancel": "dialog-cancel",
    "item-copy": "edit-copy",
    "mirror": "image-flip-horizontal",
    "printer": "document-print",
    "settings": "configure",
}
# An icon that is another one turned: degrees, or "mirror"
TURNED = {
    "south": ("north", 180),
    "east": ("north", 90),
    "west": ("north", 270),
    "edit-clear-locationbar-ltr": ("edit-clear", "mirror"),
}
# The commands of the tabs, by the drawing they show; those with a
# drawing of their own name are RIBBON_OWN
RIBBON = {
    "align_bottom": "align-vertical-bottom", "align_hcenter": "align-horizontal-center",
    "align_left": "align-horizontal-left", "align_right": "align-horizontal-right",
    "align_top": "align-vertical-top", "align_vcenter": "align-vertical-center",
    "conductor_reset": "conductor-reset", "csv_export": "export-csv",
    "group_selection": "object-group",
}

# Theme folder: (drawing, pixels)
FOLDERS = [("16x16", "16", 16), ("22x22", "22", 22), ("24x24", "24", 24), ("32x32", "16", 32),
           ("48x48", "24", 48), ("64x64", "24", 64), ("128x128", "24", 128), ("scalable", "24", 24)]


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def body(text):
    """The start tag of the drawing and what is inside it."""
    match = re.search(r"(<svg\b[^>]*>)(.*)</svg>", text, re.S)
    return match.group(1), match.group(2)


def turned(text, how, size):
    tag, inside = body(text)
    move = (f"translate({size} 0) scale(-1 1)" if how == "mirror"
            else f"rotate({how} {size // 2} {size // 2})")
    return text.replace(inside, f'\n<g transform="{move}">{inside}</g>\n')


def cropped(text):
    tag, _ = body(text)
    new = re.sub(r'\s(viewBox|width|height)="[^"]*"', "", tag)[:-1]
    return text.replace(tag, new + ' width="22" height="22" viewBox="1 1 22 22">')


def dark(text):
    for light, other in DARK.items():
        text = re.sub(light, other, text, flags=re.I)
    return text


def index(name, parent):
    lines = ["[Icon Theme]", f"Name={name}", "Comment=FaseCAD icons", f"Inherits={parent}"]
    dirs = [f for f, _, _ in FOLDERS] + [f + "@2" for f, _, _ in FOLDERS if f != "scalable"]
    lines.append("Directories=" + ",".join(dirs))
    for folder in dirs:
        lines += ["", f"[{folder}]"]
        if folder == "scalable":
            lines += ["Size=24", "Type=Scalable", "MinSize=8", "MaxSize=256"]
        else:
            lines += [f"Size={folder.split('x')[0]}", "Type=Fixed"]
            if folder.endswith("@2"):
                lines.append("Scale=2")
    return "\n".join(lines) + "\n"


def main():
    names = sorted(p.stem for p in (SRC / "24").glob("*.svg"))
    assert names == sorted(p.stem for p in (SRC / "16").glob("*.svg")), "an icon lacks a size"
    source = {}   # name: folder of ico/fasecad its drawings are in
    for name in names:
        source[name] = ""
    for name, (other, how) in TURNED.items():
        for size in (24, 16):
            text = (SRC / str(size) / f"{other}.svg").read_text(encoding="utf-8")
            write(SRC / "turned" / str(size) / f"{name}.svg", turned(text, how, size))
        source[name] = "turned/"
    for name, folder in source.items():
        write(SRC / folder / "22" / f"{name}.svg",
              cropped((SRC / folder / "24" / f"{name}.svg").read_text(encoding="utf-8")))
        for size in ("16", "22", "24"):
            write(SRC / "dark" / folder / size / f"{name}.svg",
                  dark((SRC / folder / size / f"{name}.svg").read_text(encoding="utf-8")))

    shown = {name: name for name in source}
    shown.update(ALIASES)
    shown.update({"ribbon-" + name: other for name, other in RIBBON.items()})
    shown.update({"ribbon-" + p.stem: p.stem for p in (ICO / "ribbon").glob("*.svg")
                  if p.stem not in RIBBON})
    rows = ["<!DOCTYPE RCC>", '<RCC version="1.0">', '    <qresource prefix="/ico">']
    for theme, parent, under in (("fasecad", "qet", ""), ("fasecad-dark", "qet-dark", "dark/")):
        write(ICO / "themes" / theme / "index.theme", index(theme, parent))
        rows.append(f'        <file alias="themes/{theme}/index.theme">themes/{theme}/index.theme</file>')
        for name, drawing in sorted(shown.items()):
            for folder, art, pixels in FOLDERS:
                for scale in (1, 2):
                    if scale == 2:
                        if folder == "scalable":
                            continue
                        art = {16: "16", 22: "22", 24: "24", 32: "16"}.get(pixels, "24")
                    rows.append(f'        <file alias="themes/{theme}/{folder}{"@2" if scale == 2 else ""}/{name}.svg">'
                                f"fasecad/{under}{source[drawing]}{art}/{drawing}.svg</file>")
    for path in sorted((SRC / "categories").glob("*.svg")) + sorted((SRC / "files").glob("*.svg")):
        rows.append(f"        <file>{path.relative_to(ICO).as_posix()}</file>")
    rows += ["    </qresource>", "</RCC>", ""]
    write(ICO / "fasecad-icons.qrc", "\n".join(rows))
    print(f"{len(source)} drawings, {len(shown)} names")


if __name__ == "__main__":
    main()
