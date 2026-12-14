import unittest

from live import parse


class Parse(unittest.TestCase):
    def test_good_line(self):
        self.assertEqual(parse("@@ off 61 -1 2 3 1500 4"),
                         ("off", {"frame": 61, "speed": -1, "state": 2, "missed": 3, "worst_us": 1500, "idle": 4}))

    def test_noise_is_ignored(self):
        for line in ("", "# kill", "@@ off 61 78", "@@ x 1 2 3 4 5", "@@ on a 2 3 4 5"):
            self.assertIsNone(parse(line))


if __name__ == "__main__":
    unittest.main()
