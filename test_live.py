import unittest

from live import parse


class Parse(unittest.TestCase):
    def test_good_line(self):
        side, d = parse("@@ off 61 -1 2 3 1500 4 10 0 -1")
        self.assertEqual(side, "off")
        self.assertEqual((d["frame"], d["speed"], d["state"], d["idle"], d["prio"], d["brake_ms"]),
                         (61, -1, 2, 4, 10, -1))

    def test_noise_is_ignored(self):
        for line in ("", "# kill", "@@ off 61 78", "@@ x 1 2 3 4 5 6 7 8 9", "@@ on a 2 3 4 5 6 7 8 9"):
            self.assertIsNone(parse(line))


if __name__ == "__main__":
    unittest.main()
