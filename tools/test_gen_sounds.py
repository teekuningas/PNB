"""The referee's whistle as gen_sounds.py writes it: its notation, its time, its one breath, and the clips it made."""

from pathlib import Path
import math
import sys
import unittest
import wave

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import gen_sounds  # noqa: E402

SOUNDS = TOOLS.parent / "data" / "sounds"


def envelope_db(samples, window_s=0.002):
    """The level of each sample's neighbourhood, in dB below the signal's loudest."""
    n = max(1, int(window_s * gen_sounds.SR))
    squares = [v * v for v in samples]
    running, out = 0.0, []
    for i, sq in enumerate(squares):
        running += sq
        if i >= n:
            running -= squares[i - n]
        out.append(math.sqrt(max(running, 0.0) / n))
    peak = max(out)
    return [20.0 * math.log10(v / peak) if v > 0.0 else -200.0 for v in out]


def onsets(samples, floor_db=-30.0, silence_s=0.010):
    """When each blast begins: the signal rises above the floor after at least `silence_s` below it. The shortest
    breath is a whole unit, far longer, so the ripple of a blast swelling in is never heard as two."""
    level = envelope_db(samples)
    starts, last_sounding = [], -math.inf
    for i, db in enumerate(level):
        t = i / gen_sounds.SR
        if db > floor_db:
            if t - last_sounding > silence_s:
                starts.append(t)
            last_sounding = t
    return starts


class WhistleTest(unittest.TestCase):
    def test_a_blast_is_written_pi_with_an_i_for_each_step_of_its_length(self):
        self.assertEqual(gen_sounds.whistle_blasts("pi piip piiip pii"), [1, 2, 3, 2])
        for wrong in ("pa", "ppi", "piipi", "pi  piip", ""):
            with self.assertRaises(ValueError, msg=wrong):
                gen_sounds.whistle_blasts(wrong)

    def test_every_signal_keeps_one_time_counted_in_pips(self):
        # A blast with k i's sounds 2k - 1 units and breathes k, so the next blast begins 3k - 1 units after it.
        unit = gen_sounds.WHISTLE_UNIT_S
        clips = gen_sounds.whistle_clips()
        for name, sound in gen_sounds.WHISTLE_SIGNALS.items():
            blasts = gen_sounds.whistle_blasts(sound)
            heard = onsets(clips[name])
            self.assertEqual(len(heard), len(blasts), name)
            for k, start, following in zip(blasts, heard, heard[1:]):
                self.assertAlmostEqual((following - start) / unit, 3 * k - 1, delta=0.12 * (3 * k - 1), msg=name)

    def test_one_referee_blows_every_signal_with_the_same_breath(self):
        peaks = {name: max(abs(v) for v in made) for name, made in gen_sounds.whistle_clips().items()}
        loudest, softest = max(peaks.values()), min(peaks.values())
        self.assertLess(20.0 * math.log10(loudest / softest), 1.5, peaks)

    def test_the_clips_in_the_game_are_the_ones_the_score_makes(self):
        for name, made in gen_sounds.whistle_clips().items():
            expected = b"".join(
                int(round(max(-1.0, min(1.0, v)) * 32767.0)).to_bytes(2, "little", signed=True) for v in made
            )
            with wave.open(str(SOUNDS / name), "rb") as clip:
                self.assertEqual(clip.readframes(clip.getnframes()), expected, f"{name}: run tools/gen_sounds.py")


if __name__ == "__main__":
    unittest.main()
