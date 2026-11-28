import binascii
import unittest

from tools.serial_check import Audit, Decoder, MAGIC, WIRE


def wire(sequence, queue=0, uart=0, flags=0):
    raw = WIRE.pack(MAGIC, 1, flags, sequence, queue, uart, 1000, 32, *([0x123] * 32), 0)
    return raw[:-2] + binascii.crc_hqx(raw[:-2], 0xffff).to_bytes(2, "little")


class SerialTest(unittest.TestCase):
    def test_recovers_from_bad_frame_and_explains_loss(self):
        data = b"noise" + wire(8) + wire(9)[:-2] + b"\x00\x00" + wire(11, queue=1, uart=1)
        decoder = Decoder()
        audit = Audit()
        for i in range(0, len(data), 7):
            for frame in decoder.feed(data[i:i + 7]):
                audit.add(frame)
        report = audit.report(decoder.bad_frames)
        self.assertEqual(report["frames"], 2)
        self.assertEqual(report["bad_frames"], 1)
        self.assertEqual(report["missing_blocks"], 2)
        self.assertEqual(report["unexplained_gaps"], [])

    def test_watchdog_reset_starts_new_sequence_segment(self):
        decoder, audit = Decoder(), Audit()
        for frame in decoder.feed(wire(29) + wire(0, flags=1) + wire(1, flags=1)):
            audit.add(frame)
        self.assertEqual(audit.watchdog_restarts, 1)
        self.assertEqual(audit.gaps, 0)

    def test_reports_lost_bytes_without_a_counter(self):
        decoder, audit = Decoder(), Audit()
        for frame in decoder.feed(wire(10) + wire(12)):
            audit.add(frame)
        self.assertEqual(audit.mismatches, [{"sequence": 12, "gap": 1, "reported": 0}])


if __name__ == "__main__":
    unittest.main()
