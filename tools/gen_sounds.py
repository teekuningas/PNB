#!/usr/bin/env python3
"""Generate PNB's crisp rudimentary matchday sound effects into data/sounds/.

Leaves the recorded audio assets untouched:
  - data/sounds/menu.flac
  - data/sounds/swing.wav
  - data/sounds/catch.wav
  - data/sounds/applause.flac
  - data/sounds/applause_short.flac

All generated clips are deterministic 16-bit mono PCM @ 44.1 kHz.
Run from the repository root:
  python3 tools/gen_sounds.py
"""

from __future__ import annotations

import math
import os
import random
import re
import struct
import wave

SR = 44100
TAU = 2.0 * math.pi


class Svf:
    """2-pole Chamberlin state-variable filter (stable for f < SR / 6)."""

    __slots__ = ("low", "band")

    def __init__(self) -> None:
        self.low = 0.0
        self.band = 0.0

    def step(self, x: float, freq_hz: float, q: float) -> tuple[float, float, float]:
        f = 2.0 * math.sin(math.pi * freq_hz / SR)
        if f > 0.85:
            f = 0.85
        damp = 1.0 / q
        self.low += f * self.band
        high = x - self.low - damp * self.band
        self.band += f * high
        return self.low, self.band, high


def fade(buf: list[float], fade_in_s: float, fade_out_s: float) -> list[float]:
    n = len(buf)
    fi = min(n, int(fade_in_s * SR))
    fo = min(n, int(fade_out_s * SR))
    for i in range(fi):
        buf[i] *= i / fi
    for i in range(fo):
        buf[n - 1 - i] *= i / fo
    return buf


def finalize(buf: list[float], fade_in_s: float, fade_out_s: float, peak_target: float = 0.88) -> list[float]:
    buf = fade(buf, fade_in_s, fade_out_s)
    peak = max((abs(v) for v in buf), default=0.0)
    if peak > 1e-6:
        scale = peak_target / peak if (peak > peak_target or peak < peak_target * 0.6) else 1.0
        buf = [max(-0.96, min(0.96, v * scale)) for v in buf]
    return buf


def write_wav(path: str, samples: list[float]) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = bytearray(len(samples) * 2)
    for i, s in enumerate(samples):
        v = max(-1.0, min(1.0, s))
        struct.pack_into("<h", pcm, i * 2, int(round(v * 32767.0)))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm)


def synth_sand_bounce() -> list[float]:
    """Dry, subtle terracotta-sand thud + brief fine grit."""
    n = int(0.075 * SR)
    rng = random.Random(0x5A4DB00E)
    grit_f = Svf()
    thud_f = Svf()
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        freq = 95.0 * math.exp(-t * 55.0) + 42.0
        phase += TAU * freq / SR
        thud = math.sin(phase) * math.exp(-t * 80.0) * 0.42
        lp, _, _ = thud_f.step(w, 260.0, 0.8)
        impact_body = lp * math.exp(-t * 68.0) * 0.45
        _, bp, _ = grit_f.step(w, 1850.0, 0.9)
        grit = bp * math.exp(-t * 58.0) * 0.28
        out[i] = thud + impact_body + grit
    return finalize(out, 0.0015, 0.014, 0.72)


def synth_board_knock() -> list[float]:
    """Dry hollow wooden stadium kickboard knock (fast-damped wood, not tonal)."""
    n = int(0.105 * SR)
    rng = random.Random(0xB0A2D77D)
    wood_f = Svf()
    snap_f = Svf()
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        m1 = math.sin(TAU * 215.0 * t) * math.exp(-t * 46.0) * 0.36
        m2 = math.sin(TAU * 472.0 * t + 0.6) * math.exp(-t * 72.0) * 0.22
        m3 = math.sin(TAU * 865.0 * t + 1.4) * math.exp(-t * 115.0) * 0.12
        _, bp_wood, _ = wood_f.step(w, 540.0, 1.4)
        _, bp_snap, _ = snap_f.step(w, 1450.0, 1.1)
        out[i] = m1 + m2 + m3 + bp_wood * math.exp(-t * 62.0) * 0.55 + bp_snap * math.exp(-t * 150.0) * 0.48
    return finalize(out, 0.001, 0.015, 0.82)


def synth_lake_splash() -> list[float]:
    """Natural lake plunge: soft cavity plop, water spray, and settling droplets."""
    n = int(0.48 * SR)
    rng = random.Random(0x1A4E591A)
    slap_f = Svf()
    spray_f = Svf()
    out = [0.0] * n
    b_phase = 0.0
    drops = [
        (0.11, 520.0, 780.0, 0.032, 0.14),
        (0.16, 680.0, 980.0, 0.026, 0.10),
        (0.22, 460.0, 690.0, 0.030, 0.09),
        (0.29, 760.0, 1080.0, 0.022, 0.07),
        (0.36, 590.0, 840.0, 0.024, 0.05),
    ]
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        b_env = math.sin(math.pi * (t / 0.095)) * math.exp(-t * 14.0) if t < 0.095 else 0.0
        b_freq = 165.0 + 165.0 * (1.0 - math.exp(-t * 28.0))
        b_phase += TAU * b_freq / SR
        plop = math.sin(b_phase) * b_env * 0.44
        _, slap_bp, _ = slap_f.step(w, 1600.0, 1.0)
        slap = slap_bp * math.exp(-t * 55.0) * 0.42
        spray_fc = 2100.0 - 1150.0 * (t / 0.48)
        _, spray_bp, _ = spray_f.step(w, spray_fc, 0.85)
        attack = min(1.0, t / 0.035)
        spray = spray_bp * attack * math.exp(-t * 7.2) * 0.52
        val = plop + slap + spray
        for d_start, f0, f1, d_dur, d_amp in drops:
            dt = t - d_start
            if 0.0 <= dt < d_dur:
                u = dt / d_dur
                f = f0 + (f1 - f0) * u
                val += math.sin(TAU * f * dt) * math.sin(math.pi * u) * d_amp
        out[i] = val
    return finalize(out, 0.002, 0.040, 0.85)


# The pelituomari's signals (§48), written as they sound: each word is one blast, and each `i` in it holds the blast
# longer, so "pi" is a quick pip and "piiip" a long call. The rulebook's marks give each signal's shape and are kept
# beside it; where the Pesäpalloliitto's own recordings of the signals (its 2026 referee training, "näytöt") show one,
# the words follow the recording. The match opens with the three long calls it ends with (the rulebook's
# "joukkueet kiilaan"), and the single long call of "peli keskeytyy" is heard as play resumes after a break.
WHISTLE_SIGNALS = {
    "whistle_match_starts_or_ends.wav": "piiip piiip piiip",  # Peli alkaa tai päättyy: — — —
    "whistle_play_stops_or_resumes.wav": "piiip",  # Peli keskeytyy tai jatkuu: —
    "whistle_illegal_hit.wav": "pi piip pi piip pi piip",  # Laiton lyönti: ·— ·— ·—
    "whistle_catch.wav": "pi pi pi pi",  # Koppi: ·······
    "whistle_burn.wav": "piip piip",  # Palo: – –
    "whistle_side_change.wav": "piiip pi pi pi pi pi",  # Vuoronvaihto: — ·····
}

# Every signal keeps one time, in tenths of a second: a blast with k i's sounds 2k - 1 tenths, and the referee breathes
# half a tenth for each i after it. So pi sounds 0.1 s, piip 0.3 s and piiip 0.5 s, breathing 0.05, 0.10 and 0.15 s.
# The federation's recordings measure a pip at 0.08-0.13 s, a piip at 0.25-0.31 s, a piiip at 0.53 s, and breaths of
# 0.045 s after a pip and 0.07-0.13 s after a piip.
WHISTLE_UNIT_S = 0.100


def whistle_blast_s(k: int) -> float:
    """How long a blast with k i's sounds."""
    return (2 * k - 1) * WHISTLE_UNIT_S


def whistle_breath_s(k: int) -> float:
    """How long the referee breathes after a blast with k i's."""
    return k * WHISTLE_UNIT_S / 2.0


# The voice, measured from a CC0 recording of a referee's pea whistle: a ~2820 Hz tone that holds ~8% flat for its
# first ~35 ms and then steps up into pitch, its pea rattling it mostly in pitch (±100 Hz rms at ~69 Hz) and only a
# little in loudness, with a second harmonic 22 dB and a third 29 dB below it, over a faint airy breath. Dry: our
# ground is open air, not the recording's gymnasium. Every blast is tongued, as the federation's recordings are, the
# same whatever its length: it sounds within a few ms with an accent a few dB above its body, and stops as sharply.
WHISTLE_F0 = 2810.0
WHISTLE_RATTLE_HZ = 69.0
WHISTLE_RATTLE_DEV = 150.0
WHISTLE_RATTLE_AM = 0.13
WHISTLE_ONSET_DIP = 0.085
WHISTLE_ONSET_HOLD_S = 0.035
WHISTLE_ONSET_STEP_S = 0.015
WHISTLE_H2 = 0.13
WHISTLE_H3 = 0.072
WHISTLE_RISE_S = 0.004
WHISTLE_FALL_S = 0.008
WHISTLE_ACCENT_DB = 4.0
WHISTLE_ACCENT_S = 0.010


def whistle_blasts(sound: str) -> list[int]:
    """The i's of each blast of a signal written as it sounds: its k."""
    blasts = []
    for word in sound.split(" "):
        if not re.fullmatch(r"pi+p?", word):
            raise ValueError(f"a whistle blast is written pi, piip, piiip ...: {word!r}")
        blasts.append(word.count("i"))
    return blasts


def synth_whistle_blast(dur: float, rng: random.Random) -> list[float]:
    """One blast of the pea whistle: no two quite alike, as no two breaths are."""
    dur *= rng.uniform(0.94, 1.06)
    n = int(dur * SR)
    accent = 10.0 ** (WHISTLE_ACCENT_DB / 20.0) - 1.0
    pressure = rng.uniform(0.992, 1.008)
    level = rng.uniform(0.89, 1.0)
    rattle_rate = WHISTLE_RATTLE_HZ * rng.uniform(0.95, 1.05)
    hold = min(WHISTLE_ONSET_HOLD_S, dur * 0.25)
    breath_f = Svf()
    air_f = Svf()
    out = [0.0] * n
    phase = rng.uniform(0.0, TAU)
    rattle_phase = rng.uniform(0.0, TAU)
    for i in range(n):
        t = i / SR
        env = min(1.0, t / WHISTLE_RISE_S, (dur - t) / WHISTLE_FALL_S)
        env = env * env * (3.0 - 2.0 * env) * (1.0 + accent * math.exp(-t / WHISTLE_ACCENT_S))
        # The pea is irregular: its rate wanders a little from cycle to cycle.
        rattle_phase += TAU * rattle_rate * (1.0 + 0.04 * math.sin(TAU * 3.1 * t + rattle_phase * 0.01)) / SR
        rattle = math.sin(rattle_phase)
        # The pea catches a moment after the breath begins, and the pitch steps up as it does.
        catch = min(1.0, max(0.0, (t - hold) / WHISTLE_ONSET_STEP_S))
        onset = 1.0 - WHISTLE_ONSET_DIP * (1.0 - catch * catch * (3.0 - 2.0 * catch))
        sag = 1.0 - 0.02 * max(0.0, 1.0 - (dur - t) / WHISTLE_FALL_S)
        freq = WHISTLE_F0 * pressure * onset * sag + WHISTLE_RATTLE_DEV * rattle
        phase += TAU * freq / SR
        tone = math.sin(phase) + WHISTLE_H2 * math.sin(2.0 * phase) + WHISTLE_H3 * math.sin(3.0 * phase)
        tone *= 1.0 + WHISTLE_RATTLE_AM * rattle
        _, bp, _ = breath_f.step(rng.uniform(-1.0, 1.0), WHISTLE_F0, 2.2)
        _, _, air = air_f.step(rng.uniform(-1.0, 1.0), 5200.0, 0.7)
        out[i] = (tone * 0.42 + bp * 0.012 + air * 0.010) * env * level
    return out


def synth_whistle_signal(sound: str, seed: int) -> list[float]:
    """A §48 signal, blown blast by blast."""
    rng = random.Random(seed)
    out: list[float] = []
    blasts = whistle_blasts(sound)
    for i, k in enumerate(blasts):
        out.extend(synth_whistle_blast(whistle_blast_s(k), rng))
        if i + 1 < len(blasts):
            out.extend([0.0] * int(whistle_breath_s(k) * rng.uniform(0.92, 1.08) * SR))
    # Not normalised: one referee blows every signal with the same breath, so a blast is as loud in one signal as in
    # any other.
    return fade(out, 0.001, 0.004)


def whistle_clips() -> dict[str, list[float]]:
    """Every whistle signal, each blown from its own seed."""
    return {
        name: synth_whistle_signal(sound, 0x9111E000 + i) for i, (name, sound) in enumerate(WHISTLE_SIGNALS.items())
    }


def synth_hutunkeitto_clack() -> list[float]:
    """Crisp dry wooden grip tap for hutunkeitto."""
    n = int(0.060 * SR)
    rng = random.Random(0x40704E17)
    click_f = Svf()
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        m1 = math.sin(TAU * 520.0 * t) * math.exp(-t * 72.0) * 0.44
        m2 = math.sin(TAU * 1320.0 * t + 0.5) * math.exp(-t * 105.0) * 0.26
        _, bp, _ = click_f.step(rng.uniform(-1.0, 1.0), 1250.0, 1.8)
        out[i] = m1 + m2 + bp * math.exp(-t * 145.0) * 0.30
    return finalize(out, 0.001, 0.008, 0.80)


def main() -> None:
    clips = {
        "sand_bounce.wav": synth_sand_bounce(),
        "board_knock.wav": synth_board_knock(),
        "lake_splash.wav": synth_lake_splash(),
        **whistle_clips(),
        "hutunkeitto_clack.wav": synth_hutunkeitto_clack(),
    }
    for name, samples in clips.items():
        path = os.path.join("data", "sounds", name)
        write_wav(path, samples)
        print(f"wrote {path:36s} ({len(samples)/SR*1000:6.1f} ms, {os.path.getsize(path)/1024:5.1f} KiB)")


if __name__ == "__main__":
    main()
