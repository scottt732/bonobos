"""Passes the device's network traffic on, for `bonobos.py tether`.

The device sends IP packets over the cable. They end here: TCP and UDP go on as ordinary connections
of this program, so they take the same way as those of any app, also through a VPN, and need no
special rights. Names are looked up by the system. Other protocols and IPv6 are not passed on.
"""

import errno
import ipaddress
import os
import secrets
import socket
import struct
import threading
import time
from concurrent.futures import ThreadPoolExecutor

DEVICE, COMPUTER = "192.0.2.2", "192.0.2.1"     # The same as in the firmware's tether.cpp
MTU = 1500
MSS = MTU - 40
BUFFER = 65535                  # For each direction of a connection. Also the largest window.
ON_THE_WAY = 24 * 1024          # Of all connections together; the device's cable buffer holds 48 KB
CONNECT_S, UDP_IDLE_S, TCP_IDLE_S = 10, 60, 15 * 60
RESEND_S, RESEND_MAX_S, RESENDS = 1.0, 8.0, 8
MAX_UDP = MAX_TCP = 64         # The device itself can have fewer

FIN, SYN, RST, PSH, ACK = 1, 2, 4, 8, 16
MASK = 0xFFFFFFFF
EVERYONE = "224.0.0.251", 5353    # Where a device asks for names that end in .local
BUSY = (errno.EAGAIN, errno.EWOULDBLOCK, errno.EINPROGRESS)


def checksum(data):
    if len(data) % 2:
        data += b"\0"
    total = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while total > 0xFFFF:
        total = (total & 0xFFFF) + (total >> 16)
    return ~total & 0xFFFF


def packet(protocol, source, target, body, number=0):
    """An IP packet. The checksum in the body is filled in: at 16 for TCP, at 6 for UDP."""
    source, target = socket.inet_aton(source), socket.inet_aton(target)
    at = 16 if protocol == socket.IPPROTO_TCP else 6
    pseudo = source + target + struct.pack("!BBH", 0, protocol, len(body))
    body = body[:at] + struct.pack("!H", checksum(pseudo + body) or 0xFFFF) + body[at + 2:]
    header = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(body), number, 0x4000, 64, protocol, 0, source, target)
    return header[:10] + struct.pack("!H", checksum(header)) + header[12:] + body


def segment(source, target, seq, ack, flags, window, data=b"", options=b""):
    (source, source_port), (target, target_port) = source, target
    head = struct.pack("!HHIIBBHHH", source_port, target_port, seq & MASK, ack & MASK, (20 + len(options)) // 4 << 4, flags, window, 0, 0)
    return packet(socket.IPPROTO_TCP, source, target, head + options + data)


def datagram(source, target, data):
    head = struct.pack("!HHHH", source[1], target[1], 8 + len(data), 0)
    return packet(socket.IPPROTO_UDP, source[0], target[0], head + data)


def is_this_computer(address):
    """Then the connection would come from the same address. Sends nothing."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect((address, 9))
            return probe.getsockname()[0] == address
        except OSError:
            return False


def allowed(address, port, own_ports=()):
    """
    Not what listens for this computer alone, nor what is meant for everyone on a network. Of what this computer
    offers to its network, only the given ports: for its firewall, these connections are its own.
    """
    ip = ipaddress.ip_address(address)
    if (ip.is_loopback or ip.is_link_local or ip.is_multicast or ip.is_unspecified or
            address in ("255.255.255.255", COMPUTER)):
        return False
    return port in own_ports or not is_this_computer(address)


class Stream:
    """One TCP connection: the far end's part towards the device, and a socket to the far end"""

    def __init__(self, network, device, far, seq, mss, window):
        self.network, self.device, self.far = network, device, far
        self.first, self.mss, self.window = seq, min(mss, MSS), window
        self.received = seq + 1 & MASK          # Next number from the device
        self.start = secrets.randbits(32)
        # Positions in what goes to the device: SYN is 0, data starts at 1. `out` begins at `taken`.
        self.taken = self.sent = self.top = 0
        self.out, self.inbox = bytearray(), bytearray()
        self.connected = self.far_done = self.device_done = self.closed = False
        self.end_taken = False                  # The device knows that there is no more
        self.repeats, self.resent_at = 0, -1
        self.resends, self.due = 0, network.now() + CONNECT_S
        self.told = BUFFER                      # The window the device knows
        self.used = network.now()
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.socket.setblocking(False)
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        problem = self.socket.connect_ex(far)
        if problem and problem not in BUSY:
            self.abort()

    # Towards the device

    def send(self, position, flags, data=b"", options=b""):
        self.told = BUFFER - len(self.inbox)
        self.network.send(segment(self.far, self.device, self.start + position, self.received, flags, self.told, data, options))

    def end(self):
        """The position after all that is known to go to the device"""
        return self.taken + len(self.out) + (self.far_done and not self.end_taken) if self.taken else 1

    def transmit(self):
        while self.connected and not self.closed and self.sent < self.end():
            if self.sent == 0:
                self.send(0, SYN | ACK, options=struct.pack("!BBH", 2, 4, MSS))
                self.sent = 1
            elif not self.taken:
                return                          # The device hasn't answered yet
            else:
                at = self.sent - self.taken
                room = min(self.mss, self.window - at, self.network.share() - at, self.network.room())
                data = bytes(self.out[at:at + max(room, 0)])
                if data:
                    self.send(self.sent, ACK | PSH, data)
                    self.sent += len(data)
                elif at == len(self.out) and self.far_done:
                    self.send(self.sent, ACK | FIN)
                    self.sent += 1
                else:
                    break
            self.top = max(self.top, self.sent)
        if self.due is None and self.unanswered():
            self.due = self.network.now() + RESEND_S

    def unanswered(self):
        """Whether the device has to say something next. Not while this only waits for its share of the cable."""
        return self.sent > self.taken or bool(self.taken and self.out and not self.window)

    def resend(self):
        """From the first that the device hasn't confirmed"""
        self.sent = self.taken
        at_wall = self.taken and self.window == 0 and self.out
        if at_wall:                             # The news of a larger window may have got lost
            self.send(self.taken, ACK, bytes(self.out[:1]))
            self.sent, self.top = self.taken + 1, max(self.top, self.taken + 1)
        else:
            self.transmit()

    def tick(self, now):
        if now - self.used > TCP_IDLE_S:
            self.abort()                        # Forgotten by an app, perhaps
        if self.closed or self.due is None or now < self.due:
            return
        if not self.connected or self.resends == RESENDS:
            self.abort()
            return
        self.resends += 1
        self.due = now + min(RESEND_S * 2 ** self.resends, RESEND_MAX_S)
        self.resend()

    # From the device

    def take(self, seq, ack, flags, window, data):
        self.used = self.network.now()
        if flags & RST:
            self.close()
            return
        if not self.connected:
            return
        if flags & SYN:
            if not self.taken:
                self.resend()                   # Our answer got lost
            return
        if flags & ACK:
            self.confirm(ack, window, bool(data or flags & FIN))
        size = len(data)
        ahead = seq - self.received & MASK
        if ahead >= 1 << 31:                    # Starts with something known
            known = (1 << 32) - ahead
            if known >= size + bool(flags & FIN):
                self.send(self.sent, ACK)
                return
            data = data[known:]
        elif ahead:                             # Something before it is missing
            self.send(self.sent, ACK)
            return
        space = BUFFER - len(self.inbox)
        whole = len(data) <= space
        self.inbox += data[:space]
        self.received = self.received + min(len(data), space) & MASK
        if flags & FIN and whole and not self.device_done:
            self.device_done = True
            self.received = self.received + 1 & MASK
        self.flush()
        if not self.closed:
            if size or flags & FIN:
                self.send(self.sent, ACK)
            self.transmit()
            self.finish()

    def confirm(self, ack, window, more):
        position = self.taken + (ack - self.start - self.taken & MASK)
        if position > self.top:
            return
        if position == self.taken:
            if not self.window:
                self.resends = 0                # It is busy, but there
            if window == self.window and not more and self.sent > self.taken:
                self.repeats += 1
                if self.repeats == 3 and self.resent_at != self.taken:
                    self.resent_at = self.taken
                    self.resend()
        else:
            data = position - max(self.taken, 1)
            self.end_taken = data > len(self.out)       # The end has a number of its own, behind the data
            del self.out[:data]
            self.taken, self.sent = position, max(self.sent, position)
            self.repeats = self.resends = 0
            self.due = self.network.now() + RESEND_S if self.unanswered() else None
        self.window = window

    # The socket to the far end

    def wants(self):
        """Whether to wait for something to read, and for being able to write"""
        return self.connected and not self.far_done and len(self.out) < BUFFER, bool(self.inbox) or not self.connected

    def readable(self):
        try:
            data = self.socket.recv(16384)
        except OSError as error:
            if error.errno not in BUSY:
                self.abort()
            return
        self.used = self.network.now()
        self.out += data
        self.far_done = self.far_done or not data
        self.transmit()
        self.finish()

    def writable(self):
        if self.connected:
            told = self.told
            self.flush()
            if not self.closed and told < BUFFER // 2 <= BUFFER - len(self.inbox):
                self.send(self.sent, ACK)       # There is room again
            self.finish()
        elif self.socket.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR):
            self.abort()
        else:
            self.connected, self.due = True, None
            self.transmit()

    def flush(self):
        try:
            while self.inbox:
                del self.inbox[:self.socket.send(self.inbox)]
            if self.device_done:
                self.socket.shutdown(socket.SHUT_WR)
        except OSError as error:
            if error.errno == errno.ENOTCONN:
                return                          # The far end is gone as well
            if error.errno not in BUSY:
                self.abort()

    def finish(self):
        if self.far_done and self.device_done and not self.inbox and self.taken == self.end():
            self.close()

    def abort(self):
        if not self.closed:
            self.network.send(segment(self.far, self.device, self.start + self.sent if self.connected else 0, self.received, RST | ACK, 0))
            self.close()

    def close(self):
        self.closed = True
        self.socket.close()


class Datagrams:
    """What the device sends from one port to one other"""

    def __init__(self, network, device, far):
        self.network, self.device, self.far = network, device, far
        self.used = network.now()
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.setblocking(False)
        self.socket.connect(far)

    def readable(self):
        try:
            data = self.socket.recv(65536)
        except OSError:
            return
        self.used = self.network.now()
        if len(data) <= MTU - 28:
            self.network.send(datagram(self.far, self.device, data))


def look_up(name):
    """The addresses, or how the lookup failed as a DNS result code"""
    try:
        found = {entry[4][0] for entry in socket.getaddrinfo(name, None, socket.AF_INET, socket.SOCK_STREAM)}
        # This computer's own .local name also gives its loopback addresses, which the device can't use
        outside = {address for address in found if not ipaddress.ip_address(address).is_loopback}
        return sorted(outside or found)[:4], 0
    except socket.gaierror as error:
        return [], 3 if error.errno == socket.EAI_NONAME else 2
    except (OSError, UnicodeError):
        return [], 2


def question(query):
    """The name, its type and where the question ends"""
    at, labels = 12, []
    while size := query[at]:
        if size > 63:
            raise ValueError("compressed")
        labels.append(query[at + 1:at + 1 + size].decode("ascii"))
        at += 1 + size
    kind, = struct.unpack_from("!H", query, at + 1)
    if len(query) < at + 5:
        raise ValueError("too short")
    return ".".join(labels), kind, at + 5


def answer(query, resolve):
    name, kind, end = question(query)
    # Without addresses for IPv6 the device takes the others
    addresses, code = resolve(name) if kind == 1 else ([], 0)
    head = query[:2] + struct.pack("!HHHHH", 0x8180 | code, 1, len(addresses), 0, 0)
    records = b"".join(struct.pack("!HHHIH4s", 0xC00C, 1, 1, 30, 4, socket.inet_aton(address)) for address in addresses)
    return head + query[12:end] + records


class Network:
    def __init__(self, send, now=time.monotonic, resolve=look_up, may_reach=allowed):
        self.send, self.now, self.resolve, self.may_reach = send, now, resolve, may_reach
        self.streams, self.datagrams, self.round = {}, {}, 0
        self.lookups = ThreadPoolExecutor(4, thread_name_prefix="lookup")
        self.found, self.lock = [], threading.Lock()
        self.wake_reader, self.wake_writer = os.pipe()

    def room(self):
        """What the cable can still take"""
        return ON_THE_WAY - sum(stream.sent - stream.taken for stream in self.streams.values())

    def share(self):
        """How much of that one connection may use, so that a long download leaves some to the others"""
        busy = sum(stream.connected and stream.taken < stream.end() for stream in self.streams.values())
        return max(ON_THE_WAY // max(busy, 1), MSS)

    def receive(self, data):
        """An IP packet from the device"""
        if len(data) < 20 or data[0] >> 4 != 4:
            return
        head, size, part = (data[0] & 15) * 4, *struct.unpack_from("!HxxH", data, 2)
        if part & 0x3FFF or size > len(data):   # Fragments: nothing here sends such large ones
            return
        source, target, body = socket.inet_ntoa(data[12:16]), socket.inet_ntoa(data[16:20]), data[head:size]
        if data[9] == socket.IPPROTO_TCP and len(body) >= 20:
            self.tcp(source, target, body)
        elif data[9] == socket.IPPROTO_UDP and len(body) >= 8:
            self.udp(source, target, body)

    def tcp(self, source, target, body):
        source_port, target_port, seq, ack, offset, flags, window = struct.unpack_from("!HHIIBBH", body)
        head = (offset >> 4) * 4
        device, far, data = (source, source_port), (target, target_port), body[head:]
        stream = self.streams.get((device, far))
        if stream and flags & SYN and seq != stream.first:
            stream.close()                      # The device started anew
            stream = None
        if stream:
            stream.take(seq, ack, flags, window, data)
        elif flags & SYN and len(self.streams) < MAX_TCP and self.may_reach(target, target_port):
            mss, at = 536, 20
            while at + 4 <= head and body[at]:
                if body[at] == 2:
                    mss, = struct.unpack_from("!H", body, at + 2)
                at += 1 if body[at] == 1 else max(body[at + 1], 2)
            stream = Stream(self, device, far, seq, mss, window)
            if not stream.closed:
                self.streams[device, far] = stream
        elif not flags & RST:
            after = seq + len(data) + bool(flags & SYN) + bool(flags & FIN)
            self.send(segment(far, device, ack if flags & ACK else 0, after, RST | ACK, 0))
        self.clean()

    def udp(self, source, target, body):
        source_port, target_port, size = struct.unpack_from("!HHH", body)
        device, far, data = (source, source_port), (target, target_port), body[8:size]
        if target_port == 53 or far == EVERYONE:
            # No answer comes from an address of a group
            server = (COMPUTER, target_port) if far == EVERYONE else far
            self.lookups.submit(self.look_up, device, server, data)
            return
        if not self.may_reach(target, target_port):
            return
        known = self.datagrams.get((device, far))
        try:
            if not known:
                if len(self.datagrams) >= MAX_UDP:
                    oldest = min(self.datagrams, key=lambda key: self.datagrams[key].used)
                    self.datagrams.pop(oldest).socket.close()
                known = self.datagrams[device, far] = Datagrams(self, device, far)
            known.used = self.now()
            known.socket.send(data)
        except OSError:
            pass                                # As lost as on any network

    def look_up(self, device, far, query):
        try:
            reply = datagram(far, device, answer(query, self.resolve))
        except (ValueError, IndexError, struct.error):
            return
        with self.lock:
            self.found.append(reply)
        os.write(self.wake_writer, b".")

    def waits_for(self):
        """What to give to select()"""
        readers, writers = [self.wake_reader, *(d.socket for d in self.datagrams.values())], []
        for stream in self.streams.values():
            read, write = stream.wants()
            if read:
                readers.append(stream.socket)
            if write:
                writers.append(stream.socket)
        return readers, writers

    def work(self, readers, writers):
        """With what select() returned. Also call it without, a few times a second."""
        if self.wake_reader in readers:
            os.read(self.wake_reader, 4096)
        with self.lock:
            found, self.found = self.found, []
        for reply in found:
            self.send(reply)
        for each in [*self.streams.values(), *self.datagrams.values()]:
            if each.socket in writers:
                each.writable()
            if each.socket in readers and each.socket.fileno() >= 0:
                each.readable()
        now, streams = self.now(), list(self.streams.values())
        self.round += 1
        first = self.round % max(len(streams), 1)       # Another one each time
        for stream in streams[first:] + streams[:first]:
            stream.tick(now)
            stream.transmit()                   # Others may have made room
        for key in [key for key, each in self.datagrams.items() if now - each.used > UDP_IDLE_S]:
            self.datagrams.pop(key).socket.close()
        self.clean()

    def clean(self):
        for key in [key for key, stream in self.streams.items() if stream.closed]:
            del self.streams[key]

    def close(self):
        for each in [*self.streams.values(), *self.datagrams.values()]:
            each.socket.close()
        self.streams, self.datagrams = {}, {}
        self.lookups.shutdown(wait=False, cancel_futures=True)
