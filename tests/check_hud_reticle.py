"""Check actual Player output for the demo's opt-in centre marker."""
from pathlib import Path
import sys

with Path(sys.argv[1]).open("rb") as image:
    assert image.readline().strip() == b"P6", "expected Player RGB PPM"
    width, height = map(int, image.readline().split())
    assert image.readline().strip() == b"255"
    pixels = image.read()
assert width > 16 and height > 16 and len(pixels) == width * height * 3

def is_marker(x, y):
    offset = (y * width + x) * 3
    r, g, b = pixels[offset:offset + 3]
    return r > 180 and b > 180 and g < 100

# The game-authored magenta cross has a filled centre and is surrounded by
# transparent pixels. Test a small neighbourhood, not a single rounded pixel.
centre = sum(is_marker(x, y) for y in range(height // 2 - 2, height // 2 + 3)
             for x in range(width // 2 - 2, width // 2 + 3))
assert centre >= 4, f"reticle missing or off-centre: {centre}/25 marker pixels"
print(f"Verified centre marker in real {width}x{height} Player screenshot ({centre}/25 pixels)")
