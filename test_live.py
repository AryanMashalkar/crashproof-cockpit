import unittest

from live import allowed, parse


class Parse(unittest.TestCase):
    def test_good_line(self):
        side, d = parse("@@ off 61 -1 2 3 1500 4 10 0 -1 2 0 7")
        self.assertEqual(side, "off")
        self.assertEqual((d["frame"], d["speed"], d["state"], d["idle"], d["prio"], d["brake_ms"], d["obs_id"], d["lane"], d["obs_ms"]),
                         (61, -1, 2, 4, 10, -1, 2, 0, 7))

    def test_noise_is_ignored(self):
        for line in ("", "# kill", "@@ off 61 78", "@@ x 1 2 3 4 5 6 7 8 9", "@@ on a 2 3 4 5 6 7 8 9"):
            self.assertIsNone(parse(line))


class Access(unittest.TestCase):
    def test_only_this_computer_without_a_key(self):
        self.assertTrue(allowed("127.0.0.1", "/cmd/kill", None))
        for path in ("/cmd/kill", "/cmd/kill?k="):
            self.assertFalse(allowed("192.168.1.7", path, None))

    def test_another_computer_needs_the_exact_key(self):
        self.assertTrue(allowed("192.168.1.7", "/phone?k=abc", "abc"))
        for path in ("/phone", "/phone?k=abd", "/?k="):
            self.assertFalse(allowed("192.168.1.7", path, "abc"))


if __name__ == "__main__":
    unittest.main()
