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

    def test_a_blast_sounds_an_odd_number_of_units_and_breathes_half_a_unit_an_i(self):
        unit = gen_sounds.WHISTLE_UNIT_S
        for k in (1, 2, 3, 4):
            self.assertAlmostEqual(gen_sounds.whistle_blast_s(k), (2 * k - 1) * unit)
            self.assertAlmostEqual(gen_sounds.whistle_breath_s(k), k * unit / 2.0)

    def test_every_signal_is_heard_keeping_that_time(self):
        clips = gen_sounds.whistle_clips()
        for name, sound in gen_sounds.WHISTLE_SIGNALS.items():
            blasts = gen_sounds.whistle_blasts(sound)
            heard = onsets(clips[name])
            self.assertEqual(len(heard), len(blasts), name)
            for k, start, following in zip(blasts, heard, heard[1:]):
                expected = gen_sounds.whistle_blast_s(k) + gen_sounds.whistle_breath_s(k)
                self.assertAlmostEqual(following - start, expected, delta=0.12 * expected, msg=name)

    def test_the_time_stays_close_to_the_federations_own_recordings(self):
        # Measured from the signals the Pesäpalloliitto recorded for its 2026 referee training ("näytöt"): the mean pip,
        # piip and piiip of the laiton, palo, koppi and aikalisä, and the mean breath after a pip and after a piip.
        sounds = {1: 0.102, 2: 0.287, 3: 0.534}
        breaths = {1: 0.045, 2: 0.087}
        for k, recorded in sounds.items():
            self.assertAlmostEqual(gen_sounds.whistle_blast_s(k), recorded, delta=0.2 * recorded, msg=f"{k} i's")
        for k, recorded in breaths.items():
            self.assertAlmostEqual(gen_sounds.whistle_breath_s(k), recorded, delta=0.2 * recorded, msg=f"after {k} i's")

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
