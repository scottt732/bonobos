"""python3 -m unittest discover tools: no device needed"""

import random
import select
import socket
import struct
import threading
import time
import unittest
import unittest.mock

import tether

LOCAL = "127.0.0.1"


class Peer:
    """The device's part of one TCP connection, with a small window and losses in both directions"""

    def __init__(self, port, lose=0.0, window=8000, seed=1):
        self.random, self.lose, self.window = random.Random(seed), lose, window
        self.arrived = []
        self.network = tether.Network(self.arrive, resolve=lambda name: (["10.20.30.40"], 0) if name == "known.test" else ([], 3),
                                  may_reach=lambda *_: True)
        self.me, self.far = (tether.DEVICE, 50000), (LOCAL, port)
        self.seq = self.first = 0xFFFFFF00      # Passes zero on the way
        self.next = None                        # Expected from the far end
        self.got, self.ended, self.reset = bytearray(), False, False
        self.confirmed = self.seq
        self.other = []

    def arrive(self, data):
        if self.random.random() >= self.lose:
            self.arrived.append(data)

    def send(self, flags, data=b"", seq=None):
        if self.random.random() >= self.lose:
            options = struct.pack("!BBH", 2, 4, 1440) if flags & tether.SYN else b""
            self.network.receive(tether.segment(self.me, self.far, self.seq if seq is None else seq, self.next or 0, flags, self.window, data, options))

    def turn(self):
        """Lets everything move once"""
        readers, writers = self.network.waits_for()
        self.network.work(*select.select(readers, writers, [], 0.002)[:2])
        arrived, self.arrived = self.arrived, []
        for data in arrived:
            assert tether.checksum(data[:20]) == 0
            protocol, body = data[9], data[20:]
            assert tether.checksum(data[12:20] + struct.pack("!BBH", 0, protocol, len(body)) + body) == 0
            if protocol != socket.IPPROTO_TCP:
                self.other.append(body[8:])
                continue
            seq, ack, offset, flags = struct.unpack_from("!IIBB", body, 4)
            data = body[(offset >> 4) * 4:]
            if flags & tether.RST:
                self.reset = True
                return
            if flags & tether.ACK and ack - self.confirmed & tether.MASK < 1 << 31:
                self.confirmed = ack
            if flags & tether.SYN:
                self.next = seq + 1 & tether.MASK
                self.send(tether.ACK, seq=self.confirmed)
            elif self.next is not None and (data or flags & tether.FIN):
                if seq == self.next:
                    self.got += data
                    self.next = seq + len(data) + bool(flags & tether.FIN) & tether.MASK
                    self.ended = self.ended or bool(flags & tether.FIN)
                self.send(tether.ACK, seq=self.confirmed)

    def until(self, done, again=None, seconds=20):
        end, repeat = time.monotonic() + seconds, 0
        while not done():
            if again and time.monotonic() > repeat:
                again()
                repeat = time.monotonic() + 0.05
            self.turn()
            if time.monotonic() > end:
                raise AssertionError("took too long")

    def connect(self):
        self.until(lambda: self.next is not None or self.reset, lambda: self.send(tether.SYN))
        self.seq = self.first + 1 & tether.MASK

    def give(self, data, end=False):
        """Sends all, from the last confirmed on until everything is"""
        base = self.seq

        def again():
            at = self.confirmed - base & tether.MASK
            for start in range(at, min(at + 8000, len(data)), 1000):
                self.send(tether.ACK, data[start:start + 1000], seq=base + start & tether.MASK)
            if end and at >= len(data):
                self.send(tether.ACK | tether.FIN, seq=base + len(data) & tether.MASK)
        self.until(lambda: self.confirmed == base + len(data) + end & tether.MASK, again)
        self.seq = self.confirmed


class Tcp(unittest.TestCase):
    def setUp(self):
        self.server = socket.create_server((LOCAL, 0))
        self.addCleanup(self.server.close)
        tether.RESEND_S, before = 0.05, tether.RESEND_S
        self.addCleanup(setattr, tether, "RESEND_S", before)

    def serve(self, reply):
        self.received = bytearray()

        def run():
            with self.server.accept()[0] as client:
                while data := client.recv(65536):
                    self.received += data
                client.sendall(reply)
        thread = threading.Thread(target=run, daemon=True)
        thread.start()
        self.addCleanup(thread.join, 5)

    def exchange(self, lose, size, seed=1):
        request, reply = random.Random(2).randbytes(size), random.Random(3).randbytes(size)
        self.serve(reply)
        peer = Peer(self.server.getsockname()[1], lose, seed=seed)
        self.addCleanup(peer.network.close)
        peer.connect()
        peer.give(request, end=True)
        peer.until(lambda: peer.ended)
        self.assertEqual(self.received, request)
        self.assertEqual(peer.got, reply)
        peer.until(lambda: not peer.network.streams, lambda: peer.send(tether.ACK))
        self.assertFalse(peer.reset)

    def test_both_directions(self):
        self.exchange(0, 300_000)

    def test_with_losses(self):
        for seed in range(1, 6):
            with self.subTest(seed=seed):
                self.exchange(0.1, 60_000, seed)

    def test_nobody_listens(self):
        port = self.server.getsockname()[1]
        self.server.close()
        peer = Peer(port)
        self.addCleanup(peer.network.close)
        peer.connect()
        self.assertTrue(peer.reset)
        self.assertFalse(peer.network.streams)

    def test_a_closed_window_opens_again(self):
        self.serve(b"x" * 20_000)
        peer = Peer(self.server.getsockname()[1])
        self.addCleanup(peer.network.close)
        peer.connect()
        peer.window = 0
        peer.give(b"go", end=True)
        until = time.monotonic() + 0.3
        peer.until(lambda: time.monotonic() > until)
        self.assertLess(len(peer.got), 20)      # Nothing but tries
        peer.window = 8000                      # Told only in answer to a try
        peer.until(lambda: peer.ended)
        self.assertEqual(len(peer.got), 20_000)

    def test_all_connections_share_the_cable(self):
        self.serve(b"x" * 200_000)
        peer = Peer(self.server.getsockname()[1], window=65535)
        self.addCleanup(peer.network.close)
        peer.connect()
        most, room = 0, peer.network.room

        def measured():
            nonlocal most
            most = max(most, tether.ON_THE_WAY - room())
            return room()
        peer.network.room = measured
        peer.give(b"go", end=True)
        peer.until(lambda: peer.ended)
        self.assertLessEqual(most, tether.ON_THE_WAY)
        self.assertGreater(most, 8000)


class Sharing(unittest.TestCase):
    """What several connections do to each other, without real far ends"""

    def setUp(self):
        self.time, self.sent = 0.0, []
        self.network = tether.Network(self.sent.append, now=lambda: self.time, may_reach=lambda *_: True)
        self.addCleanup(self.network.close)
        server = socket.create_server((LOCAL, 0), backlog=100)
        self.addCleanup(server.close)
        self.far = server.getsockname()

    def open(self, port):
        self.network.receive(tether.segment((tether.DEVICE, port), self.far, 100, 0, tether.SYN, 65535))
        return self.network.streams.get(((tether.DEVICE, port), self.far))

    def established(self, port):
        stream = self.open(port)
        until = time.monotonic() + 5
        while not stream.connected and time.monotonic() < until:
            self.network.work(*select.select([], [stream.socket], [], 0.1)[:2])
        self.answer(stream, 1)
        return stream

    def answer(self, stream, position):
        self.network.receive(tether.segment(stream.device, stream.far, 101, stream.start + position, tether.ACK, 65535))

    def test_waiting_for_the_cable_is_not_silence(self):
        long, short = self.established(1000), self.established(1001)
        long.out += bytes(60_000)
        long.transmit()
        self.assertEqual(self.network.room(), 0)        # All taken before the other wanted any
        short.out += b"ping"
        for _ in range(40):
            self.time += 2
            long.due, long.used = None, self.time       # Not what is tested
            self.network.work([], [])
        self.assertFalse(short.closed)
        self.assertEqual((short.resends, short.due), (0, None))

    def test_a_long_download_leaves_room(self):
        long, short = self.established(1000), self.established(1001)
        long.out += bytes(60_000)
        long.transmit()
        short.out += bytes(5000)
        self.answer(long, 1 + 6 * tether.MSS)
        self.network.work([], [])
        self.assertGreater(short.sent, short.taken)

    def test_forgotten_connections_end(self):
        stream = self.established(1000)
        self.time += tether.TCP_IDLE_S - 1
        self.network.work([], [])
        self.assertFalse(stream.closed)
        self.time += 2
        self.network.work([], [])
        self.assertTrue(stream.closed)
        self.assertFalse(self.network.streams)

    def test_not_more_than_the_computer_can_hold(self):
        for port in range(tether.MAX_TCP):
            self.assertTrue(self.open(1000 + port))
        self.sent.clear()
        self.assertIsNone(self.open(5000))
        self.assertTrue(self.sent[0][33] & tether.RST)


class Others(unittest.TestCase):
    def ask(self, name, kind=1, server=(tether.COMPUTER, 53)):
        peer = Peer(1)
        self.addCleanup(peer.network.close)
        query = struct.pack("!HHHHHH", 77, 0x100, 1, 0, 0, 0)
        query += b"".join(bytes([len(label)]) + label.encode() for label in name.split(".")) + struct.pack("!BHH", 0, kind, 1)
        peer.network.receive(tether.datagram((tether.DEVICE, 5000), server, query))
        peer.until(lambda: peer.other)
        number, flags, _, answers = struct.unpack_from("!HHHH", peer.other[0])
        self.assertEqual(number, 77)
        return flags & 15, answers, peer.other[0]

    def test_names(self):
        code, answers, reply = self.ask("known.test")
        self.assertEqual((code, answers, reply[-4:]), (0, 1, socket.inet_aton("10.20.30.40")))
        self.assertEqual(self.ask("unknown.test")[:2], (3, 0))
        self.assertEqual(self.ask("known.test", kind=28)[:2], (0, 0))

    def test_names_in_the_house(self):
        code, answers, reply = self.ask("known.test", server=("224.0.0.251", 5353))
        self.assertEqual((code, answers, reply[-4:]), (0, 1, socket.inet_aton("10.20.30.40")))

    def test_own_name_without_loopback(self):
        entries = [(0, 0, 0, "", (address, 0)) for address in ("127.0.0.1", "127.5.6.7", "10.20.30.40")]
        with unittest.mock.patch("socket.getaddrinfo", return_value=entries):
            self.assertEqual(tether.look_up("computer.local"), (["10.20.30.40"], 0))
        with unittest.mock.patch("socket.getaddrinfo", return_value=entries[:1]):
            self.assertEqual(tether.look_up("localhost"), (["127.0.0.1"], 0))

    def test_datagrams(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as echo:
            echo.bind((LOCAL, 0))
            peer = Peer(1)
            self.addCleanup(peer.network.close)
            peer.network.receive(tether.datagram((tether.DEVICE, 5000), echo.getsockname(), b"hello"))
            data, sender = echo.recvfrom(100)
            echo.sendto(data + b"!", sender)
            peer.until(lambda: peer.other)
            self.assertEqual(peer.other, [b"hello!"])

    def test_not_what_is_only_for_this_computer(self):
        for address in ("127.0.0.1", "169.254.1.1", "224.0.0.251", "255.255.255.255", "0.0.0.0", tether.COMPUTER):
            self.assertFalse(tether.allowed(address, 80, (80,)), address)
        self.assertTrue(tether.allowed("192.0.2.77", 1883))

    def test_of_this_computer_only_named_ports(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            try:
                probe.connect(("192.0.2.77", 9))
            except OSError:
                self.skipTest("no network")
            own = probe.getsockname()[0]
        self.assertTrue(tether.allowed(own, 8000, (8000,)))
        self.assertFalse(tether.allowed(own, 5432, (8000,)))

    def test_nonsense(self):
        peer = Peer(1)
        self.addCleanup(peer.network.close)
        good = tether.segment(peer.me, peer.far, 1, 0, tether.SYN, 100)
        noise = random.Random(4)
        for _ in range(3000):
            data = bytearray(good[:noise.randrange(len(good) + 1)] + noise.randbytes(noise.randrange(30)))
            for _ in range(noise.randrange(4)):
                if len(data) > 1:
                    data[noise.randrange(1, len(data))] = noise.randrange(256)
            data[16:20] = socket.inet_aton("127.0.0.1")[:max(0, len(data) - 16)]
            peer.network.may_reach = lambda *_: False
            peer.network.receive(bytes(data))


if __name__ == "__main__":
    unittest.main()
