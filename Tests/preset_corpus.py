"""Authorized, deterministic musical test signals independent of NT-1 training data."""
import numpy as np
from scipy import signal


def _biquad_bandpass(f0, q, rate):
    w0 = 2.0 * np.pi * f0 / rate
    alpha = np.sin(w0) / (2.0 * q)
    b = np.array([alpha, 0.0, -alpha])
    a = np.array([1.0 + alpha, -2.0 * np.cos(w0), 1.0 - alpha])
    return b, a


def _norm_rms(x, target_dbfs=-18.0, peak_limit_dbfs=-2.0):
    rms = np.sqrt(np.mean(x ** 2))
    if rms > 1e-12:
        x = x * (10.0 ** (target_dbfs / 20.0) / rms)
    peak = np.max(np.abs(x))
    limit = 10.0 ** (peak_limit_dbfs / 20.0)
    if peak > limit:
        x = x * (limit / peak)
    return x.astype(np.float32)


def make_voice(rate, duration=3.0):
    """Synthesized expressive vocal phrase with formant transitions and sibilants."""
    n = int(rate * duration)
    t = np.arange(n) / rate
    rng = np.random.default_rng(3101)
    # Melodic contour (Hz) with gentle vibrato
    knots = [(0.0, 220.0), (0.6, 246.9), (1.2, 293.7), (1.9, 261.6), (2.5, 220.0), (3.0, 196.0)]
    f0 = np.interp(t, [k[0] for k in knots], [k[1] for k in knots])
    f0 *= 1.0 + 0.006 * np.sin(2.0 * np.pi * 5.2 * t)
    phase = np.cumsum(f0 / rate) % 1.0
    # Soft glottal pulse (differentiated Rosenberg-like harmonic source)
    glottal = np.sin(2.0 * np.pi * phase) + 0.55 * np.sin(4.0 * np.pi * phase) + 0.3 * np.sin(6.0 * np.pi * phase)
    for k in range(4, 16):
        glottal += (0.8 / k) * np.sin(2.0 * np.pi * k * phase)
    # Amplitude envelope for syllables
    env = np.zeros(n)
    for start, dur in [(0.05, 0.55), (0.68, 0.52), (1.28, 0.65), (2.00, 0.85)]:
        i0, i1 = int(start * rate), min(n, int((start + dur) * rate))
        w = np.hanning(i1 - i0) ** 0.4
        env[i0:i1] = np.maximum(env[i0:i1], w)
    # Formant regions across phrase (/a/ -> /e/ -> /o/ -> /a/)
    vowels = [(720, 1180, 2550), (480, 1950, 2650), (450, 820, 2450), (700, 1220, 2600)]
    voiced = np.zeros(n)
    seg_len = n // len(vowels)
    for idx, (f1, f2, f3) in enumerate(vowels):
        s = max(0, idx * seg_len - int(0.03 * rate))
        e = min(n, (idx + 1) * seg_len + int(0.03 * rate))
        chunk = glottal[s:e] * env[s:e]
        y = np.zeros_like(chunk)
        for freq, q, gain in [(f1, 7.0, 1.0), (f2, 10.0, 0.55), (f3, 14.0, 0.25)]:
            if freq < 0.45 * rate:
                b, a = _biquad_bandpass(freq, q, rate)
                y += gain * signal.lfilter(b, a, chunk)
        win = np.hanning(e - s) ** 0.25
        voiced[s:e] += y * win
    # Add brief consonant sibilance ("s" / "t") around syllable onsets
    sib_noise = signal.sosfilt(signal.butter(4, [4200, min(11000, int(0.42 * rate))], btype="band", fs=rate, output="sos"),
                               rng.standard_normal(n))
    sib_env = np.zeros(n)
    for onset in (0.04, 1.26):
        i0 = int(onset * rate)
        dur = int(0.055 * rate)
        sib_env[i0:min(n, i0 + dur)] = np.hanning(min(n, i0 + dur) - i0)
    mono = voiced + 0.35 * sib_noise * sib_env
    # Subtle studio ambience stereo spread
    delay = max(1, int(0.0004 * rate))
    stereo = np.stack([mono, 0.96 * np.roll(mono, delay) + 0.04 * mono], axis=1)
    return _norm_rms(stereo, -18.0, -3.0)


def make_drums(rate, duration=3.0):
    """Synthesized stereo drum groove with kick, snare, hats, and tom transients."""
    n = int(rate * duration)
    rng = np.random.default_rng(3102)
    left = np.zeros(n)
    right = np.zeros(n)

    def add_hit(pos_s, sig_l, sig_r=None):
        i0 = int(pos_s * rate)
        if i0 >= n:
            return
        m = min(len(sig_l), n - i0)
        left[i0:i0 + m] += sig_l[:m]
        right[i0:i0 + m] += (sig_l if sig_r is None else sig_r)[:m]

    # Kick (beats at 0.0, 0.5, 0.75, 1.5, 2.0, 2.375)
    tk = np.arange(int(0.32 * rate)) / rate
    kick = 0.95 * np.exp(-11.0 * tk) * np.sin(2.0 * np.pi * (50.0 + 95.0 * np.exp(-38.0 * tk)) * tk)
    kick += 0.35 * np.exp(-140.0 * tk) * np.sin(2.0 * np.pi * 1600.0 * tk)
    for pos in (0.05, 0.55, 0.80, 1.55, 2.05, 2.425):
        add_hit(pos, kick)

    # Snare (beats at 0.5? no: 0.30, 1.05, 1.80, 2.55 + ghost)
    ts = np.arange(int(0.24 * rate)) / rate
    snare_body = 0.55 * np.exp(-22.0 * ts) * np.sin(2.0 * np.pi * (188.0 + 45.0 * np.exp(-60.0 * ts)) * ts)
    snare_wires = signal.sosfilt(signal.butter(3, [1400, min(12000, int(0.44 * rate))], btype="band", fs=rate, output="sos"),
                                 rng.standard_normal(ts.size)) * np.exp(-26.0 * ts)
    for pos, vel in [(0.30, 1.0), (1.05, 1.0), (1.80, 1.0), (2.30, 0.45), (2.55, 1.05)]:
        add_hit(pos, vel * (snare_body + 0.65 * snare_wires), vel * (snare_body + 0.65 * np.roll(snare_wires, 7)))

    # Hi-hats every 0.125s
    th = np.arange(int(0.08 * rate)) / rate
    hp = signal.butter(4, min(6500, int(0.35 * rate)), btype="high", fs=rate, output="sos")
    for k in range(23):
        pos = 0.05 + k * 0.125
        open_hat = (k % 4 == 2)
        decay = 18.0 if open_hat else 65.0
        hat = signal.sosfilt(hp, rng.standard_normal(th.size)) * np.exp(-decay * th) * (0.28 if open_hat else 0.18)
        add_hit(pos, hat * 0.85, hat * 1.15)

    # Stereo tom fill near end
    tt = np.arange(int(0.28 * rate)) / rate
    tom1 = 0.6 * np.exp(-13.0 * tt) * np.sin(2.0 * np.pi * (130.0 + 35.0 * np.exp(-25.0 * tt)) * tt)
    tom2 = 0.6 * np.exp(-12.0 * tt) * np.sin(2.0 * np.pi * (98.0 + 25.0 * np.exp(-25.0 * tt)) * tt)
    add_hit(2.70, tom1 * 1.1, tom1 * 0.6)
    add_hit(2.82, tom2 * 0.6, tom2 * 1.1)

    return _norm_rms(np.stack([left, right], axis=1), -18.0, -1.5)


def make_bass(rate, duration=3.0):
    """Synthesized fingered/analog bassline with sub weight and pluck harmonics."""
    n = int(rate * duration)
    t = np.arange(n) / rate
    notes = [(0.05, 0.45, 55.0), (0.55, 0.22, 55.0), (0.80, 0.45, 65.41),
             (1.30, 0.45, 73.42), (1.80, 0.45, 61.74), (2.30, 0.65, 49.0)]
    y = np.zeros(n)
    for start, dur, freq in notes:
        i0, i1 = int(start * rate), min(n, int((start + dur) * rate))
        lt = np.arange(i1 - i0) / rate
        amp = (1.0 - np.exp(-180.0 * lt)) * np.exp(-2.8 * lt)
        fade = np.minimum(1.0, (i1 - i0 - np.arange(i1 - i0)) / max(1.0, 0.01 * rate))
        bright = np.exp(-14.0 * lt)
        note = (np.sin(2.0 * np.pi * freq * lt)
                + 0.45 * np.sin(4.0 * np.pi * freq * lt)
                + 0.30 * bright * np.sin(6.0 * np.pi * freq * lt)
                + 0.18 * bright * np.sin(8.0 * np.pi * freq * lt))
        y[i0:i1] += note * amp * fade
    # Gentle low-pass to resemble electric/analog bass cab
    y = signal.sosfilt(signal.butter(2, min(2800, int(0.4 * rate)), fs=rate, output="sos"), y)
    stereo = np.stack([y, 0.98 * y], axis=1)
    return _norm_rms(stereo, -16.0, -3.0)


def make_synth(rate, duration=3.0):
    """Wide stereo detuned analog synth chord + resonant arpeggio."""
    n = int(rate * duration)
    t = np.arange(n) / rate
    # Rich stereo pad chord (A minor 9: A2, E3, G3, B3, C4)
    freqs = [110.0, 164.81, 196.0, 246.94, 261.63]
    pad_l = np.zeros(n)
    pad_r = np.zeros(n)
    for idx, f in enumerate(freqs):
        det = 1.0 + 0.0035 * (idx - 2)
        pad_l += 0.25 * signal.sawtooth(2.0 * np.pi * f * det * t, width=0.5)
        pad_r += 0.25 * signal.sawtooth(2.0 * np.pi * f / det * t + 0.4, width=0.5)
    # Slow filter-like lowpass sweep via two crossfaded cutoffs
    lp_dark = signal.sosfilt(signal.butter(3, min(900, int(0.4 * rate)), fs=rate, output="sos"), np.stack([pad_l, pad_r], axis=1), axis=0)
    lp_bright = signal.sosfilt(signal.butter(3, min(5500, int(0.4 * rate)), fs=rate, output="sos"), np.stack([pad_l, pad_r], axis=1), axis=0)
    sweep = 0.5 - 0.5 * np.cos(2.0 * np.pi * t / duration)
    pad = (1.0 - sweep[:, None]) * lp_dark + sweep[:, None] * lp_bright
    # Add short pluck arpeggio notes
    arp_freqs = [440.0, 523.25, 659.25, 783.99, 659.25, 523.25, 440.0, 392.0]
    for k, af in enumerate(arp_freqs * 2):
        i0 = int((0.1 + k * 0.17) * rate)
        if i0 >= n:
            break
        m = min(int(0.16 * rate), n - i0)
        lt = np.arange(m) / rate
        pluck = (signal.sawtooth(2.0 * np.pi * af * lt, 0.2) + 0.4 * np.sin(4.0 * np.pi * af * lt)) * np.exp(-16.0 * lt)
        pan = 0.3 + 0.4 * (k % 2)
        pad[i0:i0 + m, 0] += (1.0 - pan) * 0.55 * pluck
        pad[i0:i0 + m, 1] += pan * 0.55 * pluck
    env = np.minimum(1.0, t / 0.05) * np.minimum(1.0, (duration - t) / 0.08)
    return _norm_rms(pad * env[:, None], -18.0, -3.0)


def make_piano(rate, duration=3.0):
    """Modal additive stereo piano chord progression with hammer attack & inharmonicity."""
    n = int(rate * duration)
    left = np.zeros(n)
    right = np.zeros(n)
    chords = [
        (0.05, [130.81, 196.00, 246.94, 329.63]),
        (0.80, [110.00, 164.81, 220.00, 261.63]),
        (1.55, [87.31,  174.61, 220.00, 293.66]),
        (2.30, [98.00,  196.00, 246.94, 349.23]),
    ]
    for onset, freqs in chords:
        i0 = int(onset * rate)
        m = n - i0
        lt = np.arange(m) / rate
        for f in freqs:
            note = np.zeros(m)
            inharm = 0.00018
            for k in range(1, 9):
                fk = f * k * np.sqrt(1.0 + inharm * k * k)
                if fk >= 0.44 * rate:
                    break
                decay = 1.8 + 0.9 * k
                note += (1.0 / (k ** 1.35)) * np.sin(2.0 * np.pi * fk * lt) * np.exp(-decay * lt)
            # Hammer transient
            note *= (1.0 - np.exp(-350.0 * lt))
            pan = np.clip((np.log2(f / 80.0)) / 3.0, 0.15, 0.85)
            left[i0:] += (1.0 - pan) * note
            right[i0:] += pan * note
    return _norm_rms(np.stack([left, right], axis=1), -19.0, -2.5)


def make_mix(rate, duration=3.0):
    """Balanced full stereo mix combining drums, bass, piano, synth, and vocal."""
    drums = make_drums(rate, duration)
    bass = make_bass(rate, duration)
    piano = make_piano(rate, duration)
    synth = make_synth(rate, duration)
    voice = make_voice(rate, duration)
    mix = 0.42 * drums + 0.34 * bass + 0.28 * piano + 0.24 * synth + 0.30 * voice
    return _norm_rms(mix, -18.0, -2.5)


def build_corpus(rate, duration=3.0):
    return {
        "voice": make_voice(rate, duration),
        "drums": make_drums(rate, duration),
        "bass": make_bass(rate, duration),
        "synth": make_synth(rate, duration),
        "piano": make_piano(rate, duration),
        "mix": make_mix(rate, duration),
    }


def k_weighted_lufs(audio, rate):
    """Approximate ITU-R BS.1770-4 integrated loudness (LUFS) for stereo/mono float32."""
    x = audio if audio.ndim == 2 else audio[:, None]
    # Stage 1: high-shelf (+4 dB above ~1.5 kHz), designed bilinearly at rate
    f0 = 1681.974450955533
    g = 3.999843853973347
    q = 0.7071752369554196
    k = np.tan(np.pi * f0 / rate)
    vh = 10.0 ** (g / 20.0)
    vb = vh ** 0.4996667741545416
    a0 = 1.0 + k / q + k * k
    b1 = np.array([(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0])
    a1 = np.array([1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0])
    # Stage 2: RLB high-pass (~38 Hz)
    f0_hp = 38.13547087602444
    q_hp = 0.5003270373238773
    k2 = np.tan(np.pi * f0_hp / rate)
    a0_2 = 1.0 + k2 / q_hp + k2 * k2
    b2 = np.array([1.0, -2.0, 1.0]) / a0_2
    a2 = np.array([1.0, 2.0 * (k2 * k2 - 1.0) / a0_2, (1.0 - k2 / q_hp + k2 * k2) / a0_2])

    y = signal.lfilter(b1, a1, x, axis=0)
    y = signal.lfilter(b2, a2, y, axis=0)
    # 400ms blocks with 75% overlap, simplified gating
    block = max(1, int(0.4 * rate))
    hop = max(1, int(0.1 * rate))
    energies = []
    for start in range(0, max(1, len(y) - block + 1), hop):
        seg = y[start:start + block]
        z = float(np.sum(np.mean(seg ** 2, axis=0)))
        energies.append(z)
    if not energies:
        z = float(np.sum(np.mean(y ** 2, axis=0)))
        return -0.691 + 10.0 * np.log10(max(z, 1e-12))
    e = np.array(energies)
    l_blocks = -0.691 + 10.0 * np.log10(np.maximum(e, 1e-12))
    above_abs = e[l_blocks > -70.0]
    if len(above_abs) == 0:
        return -70.0
    rel_thresh = -0.691 + 10.0 * np.log10(np.mean(above_abs)) - 10.0
    gated = above_abs[(-0.691 + 10.0 * np.log10(np.maximum(above_abs, 1e-12))) > rel_thresh]
    mean_e = np.mean(gated) if len(gated) > 0 else np.mean(above_abs)
    return float(-0.691 + 10.0 * np.log10(max(mean_e, 1e-12)))
