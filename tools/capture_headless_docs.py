#!/usr/bin/env python3
"""Capture actual headless demo output as a documentation PNG and transcript.

Usage: python tools/capture_headless_docs.py MANIFEST_EXE PREFAB_EXE [SCENE_PREFAB_EXE] [LEVEL_EXE]
Requires Pillow and DejaVu Sans Mono (or supply --font). The image renders
only real subprocess output, not a simulated editor UI. Nonzero exit status
aborts rather than drawing a pass. Raw stdout/stderr is saved alongside PNG.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont


def capture(executable, arguments, title, filename, output, font_path):
    result = subprocess.run([str(executable), *arguments], check=True,
                            capture_output=True, text=True, encoding="utf-8")
    transcript = result.stdout
    if result.stderr:
        transcript += "\n" + result.stderr
    font = ImageFont.truetype(font_path, 20)
    heading_font = ImageFont.truetype(font_path, 29)
    small_font = ImageFont.truetype(font_path, 15)
    lines = transcript.rstrip().splitlines()
    spacing = 30
    width = max(1240, int(max(font.getlength(line) for line in lines)) + 128)
    height = len(lines) * spacing + 230
    image = Image.new("RGB", (width, height), "#0b1220")
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((24, 24, width - 24, height - 24), 18,
                           fill="#111c2c", outline="#33445b", width=2)
    draw.text((52, 48), "FUHGAMEENGINE / ACTUAL HEADLESS EXECUTION / EXIT 0",
              fill="#62d4ae", font=small_font)
    draw.text((52, 78), title, fill="#e6edf7", font=heading_font)
    draw.text((52, 119), "Captured program output - not an editor UI mockup.",
              fill="#a7b9d1", font=small_font)
    draw.rounded_rectangle((48, 150, width - 48, height - 48), 10,
                           fill="#0a1321", outline="#26384d", width=1)
    for index, line in enumerate(lines):
        draw.text((64, 162 + spacing * index), line, fill="#d9e8f4", font=font)
    image.save(output / filename, optimize=True)
    (output / filename.replace(".png", ".txt")).write_text(transcript, encoding="utf-8")
    print(output / filename)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("prefab", type=Path)
    parser.add_argument("scene_prefab", type=Path, nargs="?")
    parser.add_argument("level", type=Path, nargs="?")
    parser.add_argument("--font", default="DejaVuSansMono.ttf")
    parser.add_argument("--output", type=Path, default=Path("docs/images"))
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="fuhgame-docs-") as directory:
        scratch = Path(directory).resolve()
        capture(args.manifest.resolve(), [str(scratch / "demo-project")],
                "M3.1 / Project manifest roundtrip", "m3-project-manifest.png",
                output, args.font)
        capture(args.prefab.resolve(), [], "M3.2 / Prefab schema and ECS instances",
                "m3-prefab.png", output, args.font)
        if args.scene_prefab:
            capture(args.scene_prefab.resolve(), [str(scratch / "scene-project")],
                    "M3.2 / Scene prefab and imported assets", "m3-scene-prefab.png",
                    output, args.font)
        if args.level:
            capture(args.level.resolve(), [str(scratch / "level-project")],
                    "M3.3 / Authored, procedural and hybrid levels", "m3-level.png",
                    output, args.font)


if __name__ == "__main__":
    main()
