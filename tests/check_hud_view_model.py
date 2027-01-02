"""Check actual Player output for the demo's selected magenta 3D frame."""
from pathlib import Path
import sys


def count(path):
    with Path(path).open("rb") as image:
        assert image.readline().strip() == b"P6", "expected Player RGB PPM"
        width, height = map(int, image.readline().split())
        assert image.readline().strip() == b"255"
        pixels = image.read()
    assert (width, height) == (960, 540)
    assert len(pixels) == width * height * 3

    def magenta(x, y):
        index = (y * width + x) * 3
        r, g, b = pixels[index:index + 3]
        return r > 120 and b > 110 and r > g + 35 and b > g + 30

    # Lower-right viewport only, excluding the separate centre marker or HUD cells.
    return sum(magenta(x, y)
               for y in range(int(.65 * height), int(.95 * height))
               for x in range(int(.72 * width), int(.98 * width)))


shown, hidden = map(count, sys.argv[1:])
assert shown >= 200 and shown - hidden >= 200, f"3D model missing or not hidden: {shown}/{hidden}"
print(f"Real Ego model pixels: {shown}; without HUD: {hidden}")
