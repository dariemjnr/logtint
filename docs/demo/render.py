#!/usr/bin/env python3
"""Render docs/demo.gif from real logtint output.

Usage: python3 docs/demo/render.py ./logtint docs/demo.gif

Needs Pillow and the DejaVu Sans Mono font. Each scene runs logtint on a
sample log and draws its colored output frame by frame, like a terminal.
"""
import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

COLS, ROWS = 62, 14
FONT_PATHS = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/Library/Fonts/DejaVuSansMono.ttf",
]
FONT_SIZE = 15
PAD = 14

BG = (30, 32, 38)
FG = (220, 223, 228)
PROMPT = (130, 170, 255)
COLORS = {
    31: (240, 98, 98),
    32: (120, 200, 120),
    33: (230, 195, 90),
    34: (110, 150, 240),
    35: (200, 130, 220),
    36: (90, 200, 210),
}

LOG = """\
2026-12-15 09:14:02 INFO  api: listening on :8080
2026-12-15 09:14:03 DEBUG db: pool size 8
2026-12-15 09:14:05 INFO  GET /health 200 2ms
2026-12-15 09:14:09 WARN  db: slow query took 1.8s
2026-12-15 09:14:11 INFO  GET /orders 200 41ms
2026-12-15 09:14:14 ERROR db: connection timeout
    at db_query (db.c:118)
    at handle_orders (orders.c:52)
2026-12-15 09:14:15 INFO  GET /health 200 1ms
"""

SGR = re.compile(r"\x1b\[([0-9;]*)m")


def parse(line):
    """Split one line of output into (text, fg, bold, dim, reverse) runs."""
    runs = []
    fg, bold, dim, rev = FG, False, False, False
    pos = 0
    for m in SGR.finditer(line):
        if m.start() > pos:
            runs.append((line[pos:m.start()], fg, bold, dim, rev))
        for code in (int(c) for c in (m.group(1) or "0").split(";")):
            if code == 0:
                fg, bold, dim, rev = FG, False, False, False
            elif code == 1:
                bold = True
            elif code == 2:
                dim = True
            elif code == 7:
                rev = True
            elif code == 27:
                rev = False
            elif code in COLORS:
                fg = COLORS[code]
        pos = m.end()
    if pos < len(line):
        runs.append((line[pos:], fg, bold, dim, rev))
    return runs


class Screen:
    def __init__(self, font):
        self.font = font
        box = font.getbbox("M")
        self.cw = font.getlength("M")
        self.ch = int((box[3] - box[1]) * 1.55)
        self.width = int(self.cw * COLS) + 2 * PAD
        self.height = self.ch * ROWS + 2 * PAD
        self.lines = []

    def draw(self, cursor=False):
        img = Image.new("RGB", (self.width, self.height), BG)
        d = ImageDraw.Draw(img)
        lines = self.lines[-ROWS:]
        for row, runs in enumerate(lines):
            x = PAD
            y = PAD + row * self.ch
            for text, fg, bold, dim, rev in runs:
                color = tuple(c // 2 + 20 for c in fg) if dim else fg
                w = self.cw * len(text)
                if rev:
                    d.rectangle([x, y + 1, x + w, y + self.ch - 2], fill=color)
                    color = BG
                d.text((x, y + 2), text, font=self.font, fill=color)
                if bold:
                    d.text((x + 1, y + 2), text, font=self.font, fill=color)
                x += w
            if cursor and row == len(lines) - 1:
                d.rectangle([x + 1, y + 2, x + self.cw, y + self.ch - 3], fill=FG)
        return img


def run(binary, args, log):
    out = subprocess.run([binary, "--color=always", *args, log],
                         capture_output=True, text=True, check=True)
    return out.stdout.splitlines()


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: render.py LOGTINT OUTPUT.gif")
    binary, output = os.path.abspath(sys.argv[1]), sys.argv[2]
    font_path = next((p for p in FONT_PATHS if os.path.exists(p)), None)
    if not font_path:
        sys.exit("DejaVu Sans Mono not found")
    font = ImageFont.truetype(font_path, FONT_SIZE)
    screen = Screen(font)
    frames, durations = [], []

    def frame(ms, cursor=False):
        frames.append(screen.draw(cursor))
        durations.append(ms)

    def type_command(cmd):
        prompt = [("$ ", PROMPT, True, False, False)]
        screen.lines.append(prompt)
        frame(400, cursor=True)
        for i in range(2, len(cmd) + 2, 2):
            screen.lines[-1] = prompt + [(cmd[:i], FG, False, False, False)]
            frame(55, cursor=True)
        frame(350, cursor=True)

    with tempfile.TemporaryDirectory() as tmp:
        log = os.path.join(tmp, "api.log")
        with open(log, "w") as f:
            f.write(LOG)

        # Scene 1: follow the log as lines arrive.
        type_command("logtint -f api.log")
        for line in run(binary, [], log):
            screen.lines.append(parse(line))
            frame(150 if line.lstrip("\x1b[0123456789;m").startswith(" ") else 650)
        frame(1400)
        screen.lines = []

        # Scene 2: only warnings and worse.
        type_command("logtint -l warn api.log")
        for line in run(binary, ["-l", "warn"], log):
            screen.lines.append(parse(line))
        frame(2200)
        screen.lines = []

        # Scene 3: lines that mention the database, with matches highlighted.
        type_command("logtint -e db -x pool api.log")
        for line in run(binary, ["-e", "db", "-x", "pool"], log):
            screen.lines.append(parse(line))
        frame(2800)

    frames[0].save(output, save_all=True, append_images=frames[1:],
                   duration=durations, loop=0, optimize=True)
    print(f"wrote {output}: {len(frames)} frames, "
          f"{sum(durations) / 1000:.1f}s, {os.path.getsize(output)} bytes")


if __name__ == "__main__":
    main()
