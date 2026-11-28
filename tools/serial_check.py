import argparse
import binascii
import json
import struct
import time
from dataclasses import dataclass
from pathlib import Path

MAGIC = b"\xa5\x5a"
WIRE = struct.Struct("<2sBBIIIIH32HH")
MASK = (1 << 32) - 1


@dataclass
class Frame:
    sequence: int
    queue_drops: int
    uart_drops: int
    rate: int
    watchdog: bool
    polling: bool


class Decoder:
    def __init__(self):
        self.buffer = bytearray()
        self.bad_frames = 0

    def feed(self, data):
        self.buffer.extend(data)
        while True:
            start = self.buffer.find(MAGIC)
            if start < 0:
                self.buffer[:] = self.buffer[-1:] if self.buffer.endswith(MAGIC[:1]) else b""
                return
            del self.buffer[:start]
            if len(self.buffer) < WIRE.size:
                return
            raw = self.buffer[:WIRE.size]
            _, version, flags, seq, queue, uart, rate, count, *tail = WIRE.unpack(raw)
            if version != 1 or count != 32 or binascii.crc_hqx(raw[:-2], 0xffff) != tail[-1]:
                self.bad_frames += 1
                del self.buffer[0]
                continue
            del self.buffer[:WIRE.size]
            yield Frame(seq, queue, uart, rate, bool(flags & 1), bool(flags & 2))


class Audit:
    def __init__(self):
        self.previous = None
        self.frames = 0
        self.gaps = 0
        self.queue_drops = 0
        self.uart_drops = 0
        self.watchdog_restarts = 0
        self.samples_hz = set()
        self.mismatches = []

    def add(self, frame):
        self.frames += 1
        self.samples_hz.add(frame.rate)
        if self.previous:
            old = self.previous
            distance = (frame.sequence - old.sequence) & MASK
            if frame.watchdog and (not old.watchdog or distance > MASK // 2):
                self.watchdog_restarts += 1
            elif distance == 0 or distance > MASK // 2:
                self.mismatches.append({"sequence": frame.sequence, "previous": old.sequence})
            else:
                missing = distance - 1
                queue = (frame.queue_drops - old.queue_drops) & MASK
                uart = (frame.uart_drops - old.uart_drops) & MASK
                self.gaps += missing
                self.queue_drops += queue
                self.uart_drops += uart
                if missing != queue + uart:
                    self.mismatches.append({"sequence": frame.sequence, "gap": missing, "reported": queue + uart})
        self.previous = frame

    def report(self, bad_frames):
        return {
            "frames": self.frames, "missing_blocks": self.gaps, "queue_drops": self.queue_drops,
            "uart_drops": self.uart_drops, "watchdog_restarts": self.watchdog_restarts,
            "unexplained_gaps": self.mismatches, "bad_frames": bad_frames, "sample_rates": sorted(self.samples_hz),
        }


def main():
    p = argparse.ArgumentParser()
    p.add_argument("port")
    p.add_argument("--baud", type=int, default=115200)
    p.add_argument("--seconds", type=float, default=10)
    p.add_argument("--expect-overload", action="store_true")
    p.add_argument("--expect-watchdog", action="store_true")
    p.add_argument("--out", type=Path)
    args = p.parse_args()
    if args.seconds <= 0:
        p.error("capture time must be positive")

    import serial

    decoder, audit = Decoder(), Audit()
    with serial.Serial(args.port, args.baud, timeout=0.1) as port:
        stop = time.monotonic() + args.seconds
        while time.monotonic() < stop:
            for frame in decoder.feed(port.read(512)):
                audit.add(frame)
    report = audit.report(decoder.bad_frames)
    output = json.dumps(report, indent=2) + "\n"
    print(output, end="")
    if args.out:
        args.out.write_text(output)
    failed = (
        audit.frames < 2 or audit.mismatches
        or (args.expect_overload and not audit.queue_drops)
        or (args.expect_watchdog and not audit.watchdog_restarts)
    )
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
