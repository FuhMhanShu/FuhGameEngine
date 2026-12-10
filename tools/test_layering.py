"""Check forbidden edges in flat sources and relative includes across module folders."""
from pathlib import Path
import tempfile
import unittest

from check_layering import dependencies


class LayeringTest(unittest.TestCase):
    def test_internal_edges(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary).resolve()
            for name, content in {
                "src/clock.cpp": "#include <fuhgame/platform/input.hpp>",
                "include/fuhgame/platform/input.hpp": '#include "../core/time.hpp"',
                "include/fuhgame/core/time.hpp": "#include <chrono>",
            }.items():
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content)
            self.assertEqual({(src, dst) for src, dst, _ in dependencies(root)},
                             {("core", "platform"), ("platform", "core")})


if __name__ == "__main__":
    unittest.main()
