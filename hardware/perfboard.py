#!/usr/bin/env python3
"""Perfboard layout for the zone reader: one source for the drawing and its checks.

    python3 hardware/perfboard.py --check     check both ESP32 variants
    python3 hardware/perfboard.py             check, then write docs/img/*.svg

Holes are (column, row) counted from 1 at the top left, seen from the component
side, on a 7x9 cm board with 31 columns and 26 rows at 2.54 mm. No packages
needed. The check fails if two leads share a hole, anything is off the board, a
bare link touches another net, or the joints do not add up to the circuit in
docs/diy-zone-reader.md.
"""

import re
import sys
from pathlib import Path

COLS, ROWS = 31, 26
IMG = Path(__file__).resolve().parent.parent / "docs" / "img"

# Header pins from the antenna end down to the USB end.
BOARDS = {
    # DOIT DevKit V1 order, labels D34, D35 ... VIN
    30: dict(left="EN 36 39 34 35 32 33 25 26 27 14 12 13 GND 5V".split(),
             right="23 22 TX RX 21 19 18 5 17 16 4 2 15 GND2 3V3".split(),
             file="diy-perfboard-layout.svg", name="30-pin ESP32 board"),
    # Espressif DevKitC order, labels IO34, IO35 ... 5V
    38: dict(left="3V3 EN 36 39 34 35 32 33 25 26 27 14 12 GND 13 D2 D3 CMD 5V".split(),
             right="GND2 23 22 TX RX 21 GND3 19 18 5 17 16 4 0 2 15 D1 D0 CLK".split(),
             file="diy-perfboard-layout-38pin.svg", name="38-pin ESP32 board"),
}
ZONES = [("Front/Rear Door", "32", "#d9a400"), ("Master Bedroom", "33", "#3465a4"),
         ("2nd Floor", "34", "#2e8b57"), ("Rear Windows", "35", "#8e44ad"),
         ("Front Windows", "36", "#0a9396")]
HEADER_COL, HEADER_ROW = 18, 4
LOOK = {"R1": ("5.6k", "#f0c27b"), "R2": ("15k", "#c9b8e8"), "R3": ("10k", "#a8d5ba"),
        "D": ("P6KE15A", "#8a9197"), "C": ("0.1µF", "#e6c34c")}


def layout(pins, spacing):
    """Return parts, bare links and insulated jumpers for one ESP32 variant."""
    spec = BOARDS[pins]
    parts, links, jumpers = [], [], []

    def part(ref, value, colour, *leads):          # leads: (net, hole)
        parts.append((ref, value, colour, leads))

    def link(*holes):                              # bare wire, solder side
        links.append(holes)

    def jumper(a, b, colour):                      # insulated wire
        jumpers.append((a, b, colour))

    header = {}
    for i, name in enumerate(spec["left"]):
        header[name] = (HEADER_COL, HEADER_ROW + i)
    for i, name in enumerate(spec["right"]):
        header[name] = (HEADER_COL + spacing, HEADER_ROW + i)
    net_of = {"3V3": "3V3", "5V": "5V", "GND": "GND"}
    net_of.update({gpio: f"SIG{z}" for z, (_, gpio, _) in enumerate(ZONES, 1)})
    part("U1", spec["name"], "#1d4d57",
         *((net_of.get(n, "nc:" + n), h) for n, h in header.items()))

    def tap(name):                                 # solder pad beside a header pin
        col, row = header[name]
        pad = (col - 1, row) if col == HEADER_COL else (col + 1, row)
        link((col, row), pad)
        return pad

    link((14, 2), (14, 24))                        # ground rail
    for z, (_, gpio, colour) in enumerate(ZONES, 1):
        r = 2 + 4 * (z - 1)
        part(f"J{z}", "loop", "#2f6db5", (f"Z{z}", (2, r)), ("GND", (2, r + 2)))
        link((2, r), (5, r))
        link((5, r), (5, r + 3))                   # sense node
        link((2, r + 2), (3, r + 2))
        jumper((3, r + 2), (11, r + 2), "#2b2f2e")  # loop return
        for ref, key, row, net, end in (("R3", "R3", r, f"SIG{z}", 10), ("R1", "R1", r + 1, "3V3", 10),
                                        ("R2", "R2", r + 2, "GND", 10), ("D", "D", r + 3, "GND", 10)):
            part(f"{ref}.{z}", *LOOK[key], (f"Z{z}", (5, row)), (net, (end, row)))
        link((10, r), (12, r))                     # filtered signal
        part(f"C1.{z}", *LOOK["C"], (f"SIG{z}", (12, r)), ("GND", (14, r)))
        jumper((11, r), tap(gpio), colour)
        link((10, r + 1), (12, r + 1))             # 3.3 V, daisy-chained
        if z > 1:
            jumper((12, r - 3), (11, r + 1), "#e08a2e")
        link((10, r + 2), (14, r + 2))
        link((10, r + 2), (10, r + 3))
    jumper((12, 19), tap("3V3"), "#e08a2e")

    part("J6", "5 V in", "#2f6db5", ("5V", (2, 22)), ("GND", (2, 24)))
    link((2, 22), (6, 22))
    link((5, 22), (5, 25))
    link((2, 24), (3, 24))
    jumper((3, 24), (11, 24), "#2b2f2e")
    link((10, 24), (14, 24))
    link((10, 24), (10, 25))
    part("D6", "P6KE6.8A", "#8a9197", ("5V", (5, 25)), ("GND", (10, 25)))
    vcol, vrow = tap("5V")
    link((vcol, vrow), (vcol - 1, vrow))
    jumper((6, 22), (vcol, vrow), "#c0392b")
    cap_gnd = vrow + 2
    part("C6", "100µF 16V", "#33455a", ("5V", (vcol - 1, vrow)), ("GND", (vcol - 1, cap_gnd)))
    link((14, cap_gnd), (vcol - 1, cap_gnd))
    link((14, header["GND"][1]), header["GND"])
    return parts, links, jumpers, header


def holes_on(a, b):
    (c1, r1), (c2, r2) = a, b
    assert c1 == c2 or r1 == r2, f"bare link {a}-{b} is not straight"
    return [(c, r) for c in range(min(c1, c2), max(c1, c2) + 1)
            for r in range(min(r1, r2), max(r1, r2) + 1)]


def expected(pins):
    """The circuit, as {net: {part.lead}} — written from the schematic, not the layout."""
    nets = {"GND": {"U1.GND", "J6.2", "D6.2", "C6.2"}, "3V3": {"U1.3V3"},
            "5V": {"U1.5V", "J6.1", "D6.1", "C6.1"}}
    for z, (_, gpio, _) in enumerate(ZONES, 1):
        nets[f"Z{z}"] = {f"J{z}.1", f"R1.{z}.1", f"R2.{z}.1", f"R3.{z}.1", f"D.{z}.1"}
        nets[f"SIG{z}"] = {f"R3.{z}.2", f"C1.{z}.1", f"U1.{gpio}"}
        nets["GND"] |= {f"J{z}.2", f"R2.{z}.2", f"D.{z}.2", f"C1.{z}.2"}
        nets["3V3"] |= {f"R1.{z}.2"}
    return {frozenset(v) for v in nets.values()}


def check(pins, spacing):
    parts, links, jumpers, header = layout(pins, spacing)
    errors, used, leads = [], {}, {}

    def claim(hole, who):
        if not (1 <= hole[0] <= COLS and 1 <= hole[1] <= ROWS):
            errors.append(f"{who} is off the board at {hole}")
        if hole in used:
            errors.append(f"{who} and {used[hole]} share hole {hole}")
        used[hole] = who

    for ref, _, _, pinlist in parts:
        for n, (net, hole) in enumerate(pinlist, 1):
            name = f"U1.{list(header)[n - 1]}" if ref == "U1" else f"{ref}.{n}"
            claim(hole, name)
            leads[name] = hole
    for i, (a, b, _) in enumerate(jumpers):
        claim(a, f"jumper {i} start")
        claim(b, f"jumper {i} end")

    # Join holes electrically, then compare with the schematic.
    root = {}

    def find(h):
        root.setdefault(h, h)
        while root[h] != h:
            h = root[h]
        return h

    for pts in links:
        run = holes_on(*pts)
        for a, b in zip(run, run[1:]):
            root[find(a)] = find(b)
    for a, b, _ in jumpers:
        root[find(a)] = find(b)
    groups = {}
    for name, hole in leads.items():
        groups.setdefault(find(hole), set()).add(name)
    got = {frozenset(g) for g in groups.values() if len(g) > 1}
    for g in got - expected(pins):
        errors.append("joined but should not be, or incomplete: " + ", ".join(sorted(g)))
    for g in expected(pins) - got:
        errors.append("circuit net not built as drawn: " + ", ".join(sorted(g)))

    # Bodies: lead spacing the real parts can reach (2.54 mm per hole).
    for ref, value, _, pinlist in parts:
        if len(pinlist) == 2 and ref[0] in "RD":
            span = abs(pinlist[0][1][0] - pinlist[1][1][0])
            if span < (5 if ref[0] == "D" else 4):
                errors.append(f"{ref} {value} has only {span} holes for its body")
    blocks = sorted(p[3][0][1][1] for p in parts if p[0][0] == "J")
    for a, b in zip(blocks, blocks[1:]):
        if b - a < 4:
            errors.append(f"terminal blocks at rows {a} and {b} overlap")
    return errors


def svg(pins, spacing=10):
    parts, links, jumpers, header = layout(pins, spacing)
    s, ox, oy = 24, 150, 86
    x = lambda c: ox + (c - 1) * s
    y = lambda r: oy + (r - 1) * s
    w, h = x(COLS) + 60, y(ROWS) + 176
    out = [f'<svg viewBox="0 0 {w} {h}" xmlns="http://www.w3.org/2000/svg" role="img" '
           f'font-family="-apple-system, Segoe UI, Helvetica, Arial, sans-serif" '
           f'aria-label="Perfboard layout for the zone reader with a {pins}-pin ESP32 board. '
           f'Generated by hardware/perfboard.py.">',
           f'<rect width="{w}" height="{h}" rx="8" fill="#f7f6f3" stroke="#d8d5cd"/>',
           f'<text x="20" y="30" font-size="17" font-weight="700" fill="#2b2f2e">'
           f'Zone reader on a 7x9 cm perfboard, component side: {pins}-pin ESP32</text>',
           '<text x="20" y="50" font-size="12" fill="#6d7a76">Columns and rows are numbered holes, '
           '31 x 26. Black bars are bare wire on the solder side. Coloured lines are insulated wire.</text>',
           f'<rect x="{x(1) - 16}" y="{y(1) - 16}" width="{(COLS - 1) * s + 32}" '
           f'height="{(ROWS - 1) * s + 32}" rx="8" fill="#e3b778" stroke="#a3733a" stroke-width="2"/>']
    for c in range(1, COLS + 1):
        if c == 1 or c % 5 == 0:
            out.append(f'<text x="{x(c)}" y="{y(1) - 20}" font-size="10" text-anchor="middle" fill="#6d7a76">{c}</text>')
    for r in range(1, ROWS + 1):
        if r == 1 or r % 5 == 0:
            out.append(f'<text x="{x(COLS) + 26}" y="{y(r) + 4}" font-size="10" text-anchor="middle" fill="#6d7a76">{r}</text>')
        out += [f'<circle cx="{x(c)}" cy="{y(r)}" r="2.6" fill="#a87a3e"/>' for c in range(1, COLS + 1)]
    for (c1, r1), (c2, r2) in links:
        out.append(f'<path d="M{x(c1)},{y(r1)} L{x(c2)},{y(r2)}" stroke="#2b2f2e" stroke-width="7" '
                   'stroke-linecap="round" opacity=".55"/>')
    # ESP32 outline and pins
    top, bot = y(HEADER_ROW) - 60, y(HEADER_ROW + len(BOARDS[pins]["left"]) - 1) + 40
    left, right = x(HEADER_COL) - 9, x(HEADER_COL + spacing) + 9
    out.append(f'<rect x="{left}" y="{top}" width="{right - left}" height="{bot - top}" rx="6" fill="#1d4d57" opacity=".93"/>')
    mid = (left + right) / 2
    out.append(f'<text x="{mid}" y="{top + 24}" font-size="12" text-anchor="middle" fill="#cfd9dd">antenna end</text>')
    out.append(f'<text x="{mid}" y="{bot - 10}" font-size="12" text-anchor="middle" fill="#cfd9dd">USB end</text>')
    out.append(f'<text x="{mid}" y="{(top + bot) / 2}" font-size="15" font-weight="700" text-anchor="middle" fill="#fff">{pins}-pin ESP32</text>')
    wired = {"3V3": "3.3 V", "5V": "VIN / 5V", "GND": "GND"}
    wired.update({g: f"{g} = Z{z}" for z, (_, g, _) in enumerate(ZONES, 1)})
    for name, (c, r) in header.items():
        on = name in wired
        out.append(f'<circle cx="{x(c)}" cy="{y(r)}" r="4.5" fill="{"#f2d36b" if on else "#5a747c"}"/>')
        lx, anchor = (x(c) + 9, "start") if c == HEADER_COL else (x(c) - 9, "end")
        out.append(f'<text x="{lx}" y="{y(r) + 4}" font-size="{12 if on else 10}" text-anchor="{anchor}" '
                   f'font-weight="{700 if on else 400}" fill="{"#fff" if on else "#9fb3ba"}">{wired.get(name, name.rstrip("23") if name.startswith("GND") else name)}</text>')
    # Parts
    for ref, value, colour, pinlist in parts:
        if ref == "U1":
            continue
        (_, (c1, r1)), (_, (c2, r2)) = pinlist
        if ref[0] == "J":
            z = int(ref[1:]) - 1
            out.append(f'<rect x="{x(c1) - 18}" y="{y(r1) - s + 2}" width="34" height="{4 * s - 4}" rx="3" fill="{colour}"/>')
            title, sub = (f"Z{z + 1}", ZONES[z][0]) if z < 5 else ("PWR", "5.0 V from buck")
            out.append(f'<text x="{x(1) - 26}" y="{y(r1) + 4}" font-size="14" font-weight="700" text-anchor="end" fill="#2b2f2e">{title}</text>')
            out.append(f'<text x="{x(1) - 26}" y="{y(r1) + 20}" font-size="11" text-anchor="end" fill="#6d7a76">{sub}</text>')
            top_t, bot_t = ("loop", "return") if z < 5 else ("+", "−")
            for t, r in ((top_t, r1), (bot_t, r2)):
                out.append(f'<circle cx="{x(c1)}" cy="{y(r)}" r="7" fill="#cfd6dd" stroke="#1d4a80"/>')
                out.append(f'<text x="{x(c1)}" y="{y(r) + 19}" font-size="9" text-anchor="middle" fill="#fff">{t}</text>')
            continue
        if ref == "C6":
            cy = (y(r1) + y(r2)) / 2
            out.append(f'<circle cx="{x(c1)}" cy="{cy}" r="21" fill="{colour}" opacity=".9"/>')
            out.append(f'<text x="{x(c1)}" y="{cy - 3}" font-size="9" text-anchor="middle" fill="#fff">+ up</text>')
            out.append(f'<text x="{x(c1)}" y="{cy + 9}" font-size="9" text-anchor="middle" fill="#fff">100µF</text>')
        elif ref[0] == "C":
            out.append(f'<ellipse cx="{(x(c1) + x(c2)) / 2}" cy="{y(r1)}" rx="16" ry="8" fill="{colour}" stroke="#a8842b"/>')
        else:
            a, b = x(c1), x(c2)
            out.append(f'<path d="M{a},{y(r1)} H{b}" stroke="#8d9491" stroke-width="2.5"/>')
            out.append(f'<rect x="{a + 20}" y="{y(r1) - 8}" width="{b - a - 40}" height="16" rx="5" fill="{colour}" stroke="#5b5b5b"/>')
            if ref[0] == "D":      # cathode band faces the wire being protected
                out.append(f'<rect x="{a + 25}" y="{y(r1) - 8}" width="6" height="16" fill="#fff"/>')
            out.append(f'<text x="{(a + b) / 2 + (6 if ref[0] == "D" else 0)}" y="{y(r1) + 4}" font-size="11" text-anchor="middle" fill="#1b1e1d">{value}</text>')
        for c, r in ((c1, r1), (c2, r2)):
            out.append(f'<circle cx="{x(c)}" cy="{y(r)}" r="3.4" fill="#2b2f2e"/>')
    # Jumpers on top, each bent once so parallel runs stay apart
    for (c1, r1), (c2, r2), colour in jumpers:
        x1, y1, x2, y2 = x(c1), y(r1), x(c2), y(r2)
        if colour == "#2b2f2e":
            d = f"M{x1},{y1} V{y1 + 12} H{x2} V{y2}"
        elif colour == "#c0392b":
            d = f"M{x1},{y1} V{y1 + 12} H{x2} V{y2}"
        elif c2 > HEADER_COL:                      # 3.3 V round the USB end
            under = y(ROWS) - 2
            d = f"M{x1},{y1} V{y1 + 12} H{x(13)} V{under} H{x2} V{y2}"
        elif colour == "#e08a2e":
            d = f"M{x1},{y1} V{(y1 + y2) / 2 + 10} H{x2} V{y2}"
        else:
            lane = x(15) - 9 + 9 * [z[2] for z in ZONES].index(colour)
            d = f"M{x1},{y1} V{y1 + 12} H{lane} V{y2} H{x2}"
        out.append(f'<path d="{d}" fill="none" stroke="#fff" stroke-width="5" opacity=".6"/>')
        out.append(f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="3"/>')
        for px, py in ((x1, y1), (x2, y2)):
            out.append(f'<circle cx="{px}" cy="{py}" r="4" fill="{colour}"/>')
    notes = [
        "Before soldering: count your board's pins and match every label above to its silkscreen. This drawing is for "
        f"{pins} pins, rows 10 holes apart.",
        "If your two header rows are 9 holes apart, move the right-hand header one column left. Only 3.3 V lands there on the 30-pin board."
        if pins == 30 else
        "If your two header rows are 9 holes apart, move the right-hand header one column left. No wire lands on it.",
        "The white band on each P6KE diode (cathode) faces the terminal blocks. C6: long lead (+) at the top.",
        "Keep the antenna end clear of wires and metal. Lift the ESP32 off its headers to flash it: never USB and VIN at once.",
    ]
    for i, t in enumerate(notes):
        out.append(f'<text x="20" y="{y(ROWS) + 62 + 24 * i}" font-size="13" fill="#2b2f2e">{t}</text>')
    out.append("</svg>")
    return "\n".join(out) + "\n"


def firmware_mismatch():
    """The pin table here must be the one the firmware reads."""
    src = (IMG.parent.parent / "src" / "zones.cpp").read_text()
    table = re.findall(r'\{\s*(\d+),\s*"([^"]+)",\s*\d+\s*\}', src)
    return [] if table == [(g, n) for n, g, _ in ZONES] else [f"src/zones.cpp has {table}"]


def main():
    errors = firmware_mismatch()
    bad = len(errors)
    print("zone pins match src/zones.cpp: " + ("ok" if not errors else errors[0]))
    for pins in BOARDS:
        for spacing in (9, 10):
            errors = check(pins, spacing)
            bad += len(errors)
            print(f"perfboard, {pins}-pin ESP32, rows {spacing} holes apart: "
                  + ("ok" if not errors else f"{len(errors)} problem(s)"))
            for e in errors:
                print("   ", e)
    if bad:
        return 1
    if "--check" not in sys.argv:
        for pins, spec in BOARDS.items():
            (IMG / spec["file"]).write_text(svg(pins))
            print("wrote", IMG / spec["file"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
