"""Small, GL-free tests for the dependency attribution consistency guard."""
import unittest

from check_dependency_pins import check_pins


class DependencyPinTests(unittest.TestCase):
    def setUp(self):
        graphics, core, bullet = "a" * 40, "b" * 40, "c" * 40
        self.cmake = (
            f"set(FUHGAME_FUHGLGRAPHICS_GIT_TAG {graphics} CACHE STRING)\n"
            f'set(FUHGLGRAPHICS_FUHGLCORE_GIT_TAG "{core}" CACHE STRING)\n'
            f'set(FUHGAME_BULLET_GIT_TAG "{bullet}" CACHE STRING)\n'
        )
        self.inventory = (
            f"| FuhGlGraphics | {graphics} | License |\n"
            f"| FuhGLCore | {core} | License |\n"
            f"| [Bullet Physics (3.25)](https://example.invalid) | {bullet} | License |\n"
        )

    def test_exact_pins(self):
        self.assertEqual(check_pins(self.cmake, self.inventory), [])

    def test_old_hash_rejected(self):
        errors = check_pins(self.cmake, self.inventory.replace("b" * 40, "d" * 40))
        self.assertEqual(len(errors), 1)
        self.assertIn("FUHGLGRAPHICS_FUHGLCORE_GIT_TAG", errors[0])

    def test_duplicate_row_rejected(self):
        duplicate = self.inventory + self.inventory.splitlines()[1] + "\n"
        self.assertTrue(check_pins(self.cmake, duplicate))

    def test_unpinned_or_missing_values_rejected(self):
        self.assertTrue(check_pins(self.cmake.replace("a" * 40, "main"), self.inventory))
        self.assertTrue(check_pins(self.cmake, self.inventory.replace("b" * 40, "b" * 7)))
        self.assertTrue(check_pins(self.cmake, self.inventory.splitlines()[0]))
        self.assertTrue(check_pins(self.cmake + self.cmake, self.inventory))


if __name__ == "__main__":
    unittest.main()
