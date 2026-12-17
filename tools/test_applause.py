"""The crowd claps each round of applause for exactly as long as its recording lasts (src/stadium/crowd.h).

The round's length in ticks is written beside the crowd; the recording's length is in its FLAC header. This holds the
two together, so a new recording cannot leave the stands clapping on in silence, or stopping while it still sounds.
"""

from pathlib import Path
import re
import struct
import unittest

REPO = Path(__file__).resolve().parent.parent
TICK_SECONDS = 0.02


def flac_seconds(path):
    """The length of a FLAC file, from its STREAMINFO block: total samples over the sample rate."""
    data = path.read_bytes()
    if data[:4] != b"fLaC" or (data[4] & 0x7F) != 0:
        raise ValueError(f"{path} does not open with a FLAC STREAMINFO block")
    info = data[8:42]
    (packed,) = struct.unpack(">Q", info[10:18])
    sample_rate = packed >> 44
    total_samples = packed & ((1 << 36) - 1)
    return total_samples / sample_rate


def crowd_ticks(name):
    header = (REPO / "src" / "stadium" / "crowd.h").read_text()
    match = re.search(rf"#define {name} (\d+)", header)
    if match is None:
        raise ValueError(f"crowd.h defines no {name}")
    return int(match.group(1))


class ApplauseLengthTest(unittest.TestCase):
    def check(self, recording, constant):
        seconds = flac_seconds(REPO / "data" / "sounds" / recording)
        ticks = crowd_ticks(constant)
        self.assertLessEqual(
            abs(ticks * TICK_SECONDS - seconds), TICK_SECONDS,
            f"{constant} is {ticks} ticks, but {recording} lasts {seconds:.2f} s",
        )

    def test_a_cheer_is_clapped_as_long_as_the_cheer_sounds(self):
        self.check("applause.flac", "APPLAUSE_CHEER_TICKS")

    def test_a_polite_round_is_clapped_as_long_as_it_sounds(self):
        self.check("applause_short.flac", "APPLAUSE_POLITE_TICKS")


if __name__ == "__main__":
    unittest.main()
