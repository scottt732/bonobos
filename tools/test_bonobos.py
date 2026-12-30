"""The computer's side of a question on the device: python3 -m unittest discover tools"""

import json
import unittest
from unittest import mock

import bonobos


class Person:
    """A device with a question on it, and a clock that only runs while the computer waits"""

    name = "made up"

    def __init__(self, answer, after, says_so=True):
        self.now, self.answer, self.after, self.says_so = 0.0, answer, after, says_so
        self.asked, self.out = [], b""

    def write(self, data):
        _, kind, _, size, number = bonobos.HEADER.unpack_from(data)
        what = json.loads(data[bonobos.HEADER.size:bonobos.HEADER.size + size])
        if what["do"] == "hello":
            self.say("r", number, {})
            return
        self.asked.append((number, what["do"]))
        if self.now >= self.after:
            self.say("r", number, self.answer)
        elif self.says_so:
            self.say("w", number, None)

    def say(self, kind, number, payload):
        body = b"" if payload is None else json.dumps(payload).encode()
        message = bonobos.HEADER.pack(bonobos.MAGIC, ord(kind), 0, len(body), number) + body
        self.out += message + bonobos.checksum(message)

    def read(self, seconds):
        data, self.out = self.out, b""
        if not data:
            self.now += seconds
        return data


class Asking(unittest.TestCase):
    def device(self, person):
        clock = mock.patch.object(bonobos.time, "monotonic", lambda: person.now)
        clock.start()
        self.addCleanup(clock.stop)
        return bonobos.Device(person, keep_alive=False)

    def test_waits_as_long_as_the_person_takes(self):
        person = Person({"public": "ab"}, after=3 * 60 * 60)
        self.assertEqual(self.device(person).ask("pair"), {"public": "ab"})
        self.assertEqual(len(set(person.asked)), 1)         # One request, however often it was repeated
        self.assertGreater(len(person.asked), 1000)

    def test_a_no_is_a_no(self):
        with self.assertRaisesRegex(bonobos.DeviceError, "not allowed"):
            self.device(Person({"error": "It was not allowed on the device."}, after=100)).ask("pair")

    def test_a_device_that_went_away_is_not_waited_for(self):
        person = Person({}, after=10_000, says_so=False)
        with self.assertRaises(bonobos.NoAnswer):
            self.device(person).ask("app")
        self.assertLess(person.now, 100)


if __name__ == "__main__":
    unittest.main()
