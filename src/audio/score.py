"""BlackHoleCinema: sound conducted through a 246 m research vessel.

    python3 src/audio/score.py OUTPUT.wav

All sources, including the two interior impulse responses, are synthesized here.
Times are picture seconds. The last five seconds are literal zero PCM frames.
"""

import argparse
import wave

import numpy as np
from scipy import ndimage, signal


SR = 48_000
CUT = 25 * SR
TOTAL = 30 * SR
TAU = 2 * np.pi
SEED = 0x246B1AC
rng = np.random.default_rng(SEED)


def clock(seconds):
    return np.arange(round(seconds * SR), dtype=np.float64) / SR


def rise(t, start, end):
    u = np.clip((t - start) / (end - start), 0., 1.)
    return u * u * (3 - 2 * u)


def edges(t, attack, release):
    return rise(t, 0, attack) * (1 - rise(t, t[-1] - release, t[-1]))


def drift(t, rate):
    """Aperiodic control movement between -1 and 1."""
    knots = np.arange(int(t[-1] * rate) + 2)
    return np.interp(t * rate, knots, rng.uniform(-1, 1, len(knots)))


def phase(hz):
    return (TAU / SR) * np.cumsum(hz)


def rms(x):
    return np.sqrt(np.mean(x * x))


def unit(x):
    return x / max(rms(x), 1.e-12)


def band(x, low, high, order=2):
    sos = signal.butter(order, (low, high), 'bandpass', fs=SR, output='sos')
    return signal.sosfilt(sos, x)


def noise(t, low, high):
    return unit(band(rng.standard_normal(len(t)), low, high))


def frame_modes(force, root, q):
    """The same friction or valve impulse excites several welded sections."""
    y = np.zeros_like(force)
    for ratio, weight in ((1, 1), (1.72, .78), (3.11, .61), (4.78, .33), (8.65, .23)):
        b, a = signal.iirpeak(root * ratio, q * rng.uniform(.75, 1.25), fs=SR)
        y += weight * unit(signal.lfilter(b, a, force))
    return unit(y)


def interior_ir(distant):
    # First wall returns, then the longer path out along the spine and back.
    t = clock(1.65)
    h = np.zeros_like(t)
    scale = 1.42 if distant else 1.
    for ms, level in ((5, .32), (9, -.26), (16, .22), (24, .18), (36, -.12), (52, .09)):
        h[round(SR * .001 * (scale * ms + rng.uniform(-1.5, 1.5)))] += level
    h[round(SR * (2 * 246 / 5100 + rng.uniform(-.002, .002)))] += .12
    h = band(h, 90, 4200 if distant else 6200)
    # Diffuse steel and air tails. Normalize the envelope before filtering so
    # that a narrow bass band doesn't gain energy relative to the air band.
    for lo, hi, rt60, level in ((68, 340, 1.36, .53), (300, 1550, .79, .43),
                               (1450, 5200, .31, .28)):
        env = rise(t, .012, .041) * np.exp(-6.908 * t / (rt60 * scale))
        tail = rng.standard_normal(len(t)) * env / np.sqrt(np.sum(env * env))
        h += level * band(tail, lo, hi)
    return h


class Vessel:
    def __init__(self):
        self.direct = np.zeros((2, CUT))
        self.send = np.zeros_like(self.direct)

    def place(self, at, x, pan, send=.42):
        """Equal-power placement; pan can move continuously from port to starboard."""
        i = round(at * SR)
        n = min(len(x), CUT - i)
        if n <= 0:
            return
        pan = np.clip(pan, -1., 1.)
        for ch, sign in enumerate((-1, 1)):
            ear = (x * np.sqrt(1 + sign * pan))[:n]
            self.direct[ch, i:i+n] += ear
            self.send[ch, i:i+n] += send * ear

    def listen(self):
        # At 5 s we cross the bulkhead. Both positions hear the same running
        # machinery, including its history in each room's reflections.
        t = clock(5.05)
        cross = rise(t, 4.955, 5.045)
        m = len(t)
        wall = signal.butter(2, 1270, 'lowpass', fs=SR, output='sos')
        audio = np.empty_like(self.direct)
        for ch in range(2):
            drive = .76 * self.send[ch] + .24 * self.send[1 - ch]
            near = signal.oaconvolve(drive, interior_ir(False))[:CUT]
            far = signal.oaconvolve(drive[:m], interior_ir(True))[:m]
            behind = .81 * self.direct[ch, :m] + .19 * self.direct[1 - ch, :m]
            behind = .82 * signal.sosfilt(wall, behind) + 1.21 * far
            audio[ch] = self.direct[ch] + near
            audio[ch, :m] = (1 - cross) * behind + cross * audio[ch, :m]
        return audio


def strike(ship, at, hz, decay, gain, pan, contact=.38):
    """A brief contact followed by dispersive, unevenly damped plate modes."""
    t = clock(decay)
    flex = t + .00048 * (1 - np.exp(-t / .013))
    y = contact * noise(t, 410, 7350) * np.exp(-t / .006)
    for n, ratio in enumerate((1., 1.61, 2.46, 3.83, 6.39, 9.12, 13.47)):
        freq = hz * ratio * rng.uniform(.976, 1.024)
        ring = np.sin(TAU * freq * flex + rng.uniform(-1.4, 1.4))
        y += ring * np.exp(-(6.91 + 1.4 * n) * t / decay) / (1 + .57 * n)
    ship.place(at, gain * y * edges(t, .00045, .013), pan, .64)


def strain(ship, at, duration, hz, gain, pan, travel):
    # Slow bending changes the mode frequencies. A second, much faster
    # stick-slip process drives the grinding in the joints.
    t = clock(duration)
    u = t / duration
    load = 1 + .17 * rise(u, .02, .61) - .23 * rise(u, .57, 1.)
    load += .053 * drift(t, 3.8) + .014 * drift(t, 31)
    flex = np.zeros_like(t)
    for ratio, amp in ((1., .87), (1.79, .48), (2.95, .31), (5.37, .15)):
        f = hz * ratio * (load + .034 * drift(t, 7))
        flex += amp * np.sin(phase(f) + 1.6 * drift(t, 23))
    slip = np.maximum(0, np.sin(phase(17 + 11 * drift(t, 6)))) ** 5
    rasp = frame_modes(noise(t, 65, 2400) * (.32 + slip), hz * 1.45, 24)
    y = unit(.82 * flex + .64 * rasp + .33 * noise(t, 38, 175))
    pressure = edges(u, .36, .44) * (1 + .31 * drift(t, 4) + .12 * drift(t, 39))
    ship.place(at, gain * pressure * y, pan + travel * rise(u, .1, .94), .73)


def engine(ship):
    t = clock(22.4)
    # Shaft inertia bridges the misfires; the pressure in the feed lines does not.
    shaft_hz = np.interp(t, [0, 4.9, 7.95, 9.1, 12.4, 15.5, 17.3, 20.4, 21.9, 22.4],
                         [31, 32.2, 33.1, 30.6, 33, 34.4, 32.5, 35.3, 32, 24.8])
    shaft_hz += .54 * drift(t, .91) + .13 * drift(t, 9.7)
    drive = np.interp(t, [0, 5, 7.9, 9.3, 15.4, 16.6, 20.1, 21.7, 22.4],
                     [.86, 1., 1.16, .91, 1.25, 1.02, 1.34, 1.48, .81])
    for at, length, drop in ((8.04, .095, .78), (8.32, .17, .96), (8.61, .062, .62),
                             (8.79, .19, .93), (13.49, .12, .47), (18.83, .18, .57),
                             (20.48, .13, .62), (21.42, .16, .79), (21.95, .24, .95)):
        stop = at + length
        drive *= 1 - drop * (rise(t, at, at + .012) - rise(t, stop, stop + .047))
        shaft_hz -= 1.18 * drop * (rise(t, at, stop) - rise(t, stop, stop + .36))
        strike(ship, at, 77, .36, .26 * drop, -.28, .13)
        strike(ship, stop + .013, 118, .23, .16 * drop, .46, .18)
    drive *= 1 - rise(t, 22.362, 22.4)
    a = phase(shaft_hz)
    b = phase(shaft_hz * 1.018 + .26 * drift(t, 2.5))
    # Two slightly asynchronous pumps. Keep the firing harmonics audible on
    # small speakers, with turbulent noise below and between the shaft orders.
    pump = np.sin(a) + .78 * np.sin(2*a + .74) + .45 * np.sin(3*a + 1.8)
    pump += .24 * np.sin(5*a + .38 * drift(t, 18)) + .15 * np.sin(8*a)
    core = .218 * np.tanh(.96 * pump) + .117 * noise(t, 26, 91)
    ship.place(0, drive * core, -.16, .31)
    pump = .091 * np.sin(b) + .074 * np.sin(2*b + 1.3) + .042 * np.sin(4*b)
    pump += .034 * np.sin(6*b + .66 * drift(t, 22)) + .019 * np.sin(11*b)
    ship.place(0, drive * pump, .54, .48)
    sweep = rise(t, 4.96, 5.04)
    flow = .079 * noise(t, 83, 236) + .039 * noise(t, 240, 790)
    flow += .018 * noise(t, 630, 1570) + .012 * np.sin(18*a + 1.8 * drift(t, 36))
    flow *= 1 + .22 * np.sin(3*b) + .16 * drift(t, 16)
    ship.place(0, drive * flow, .58 - 1.13 * sweep, .45)
    strike(ship, 22.4, 246, .32, .24, .52)


def cabin(ship):
    t = clock(25)
    near = rise(t, 4.96, 5.04)
    coast = rise(t, 22.4, 24.98)
    for side in (-1, 1):
        vent = .026 * noise(t, 133, 426) + .014 * noise(t, 465, 1280)
        vent += .006 * noise(t, 1490, 3670)
        vent *= (1 + .23 * drift(t, 1.7)) * (1 - .67 * coast)
        ship.place(0, vent, side * (.32 + .54 * near), .25)
    fan = phase(107.5 + 1.3 * drift(t, 1.2) - 24 * coast)
    supply = .033 * np.sin(fan) + .016 * np.sin(3*fan + .19 * drift(t, 14))
    supply += .014 * noise(t, 86, 117) * (1 + .29 * np.sin(fan))
    ship.place(0, supply * (1 - .47 * coast), .31 - .77 * near, .36)
    # A small, local electrical sound survives the loss of thrust.
    dc = phase(1337 + 6 * drift(t, 22) - 184 * rise(t, 24.77, 25))
    ship.place(0, .0058 * np.sin(dc) * (.4 + near + .28 * drift(t, 9)), .72, .14)
    for at, hz, level, pan in ((1.33, 264, .063, .6), (3.81, 131, .12, -.7),
                               (5.014, 316, .082, -.82), (5.063, 183, .055, -.54),
                               (6.76, 92, .14, .44), (10.91, 165, .108, -.5),
                               (17.03, 412, .089, .7), (19.74, 107, .21, -.46),
                               (23.16, 174, .1, .48), (23.68, 607, .044, -.75),
                               (24.89, 208, .11, .37), (24.931, 428, .085, .34)):
        strike(ship, at, hz, .38, level, pan)


def warning(ship):
    # One piezo housing with a rattling grille, losing whole pulses as the
    # supply fails. The last relay closes but can barely drive the diaphragm.
    for at, length, gain in ((8.43, .35, .075), (9.63, .32, .066), (10.83, .29, .058),
                             (12.03, .3, .059), (13.23, .3, .057), (14.43, .28, .057),
                             (16.83, .26, .052), (18.03, .25, .048), (19.23, .19, .04),
                             (20.43, .18, .042), (21.63, .11, .035), (22.83, .09, .019)):
        t = clock(length)
        p = phase(783 + 22 * np.exp(-t / .011) + 4.4 * drift(t, 37))
        buzzer = np.sin(p) + .34 * np.sin(1.039*p) + .27 * np.sin(2*p + .8)
        buzzer = np.tanh(1.55 * buzzer) * (.84 + .16 * np.sin(TAU * 43 * t))
        buzzer += .11 * noise(t, 690, 1830)
        ship.place(at, gain * buzzer * edges(t, .009, .042), .58, .55)
        strike(ship, at, 431, .077, gain * .72, .58)


def rcs(ship, at, length, pan, gain):
    # Valve, impulse through the mount, turbulent line, spring return.
    strike(ship, at, 187, .19, .28, pan)
    strike(ship, at + .016, 63, .47, .27, pan * .5, .1)
    t = clock(length + .16)
    pressure = rise(t, .002, .042) * (1 - rise(t, length - .035, length + .16))
    pressure *= 1 + .22 * drift(t, 34) + .4 * np.exp(-t / .074)
    jet = .72 * noise(t, 80, 287) + .59 * noise(t, 315, 1320) + .26 * noise(t, 1320, 3560)
    ship.place(at + .01, gain * pressure * jet, pan, .55)
    line = frame_modes(noise(t, 110, 1200), 157, 19)
    ship.place(at + .028, .56 * gain * pressure * line, pan * .4, .61)
    strike(ship, at + length, 298, .19, .18, pan)


def antenna(ship):
    strike(ship, 15.55, 81, .92, .66, .74)
    strike(ship, 15.569, 302, .54, .44, .84, .75)
    # Abrupt release of tension in the antenna stays. Each wire sheds its
    # high partials faster than its fundamental, with a different pitch sag.
    for delay, hz, sag, pan in ((.012, 356, .32, .82), (.044, 619, .47, .34),
                                (.079, 236, .23, -.17)):
        t = clock(1.14)
        p = phase(hz * (1 - sag * rise(t, .008, .28) + .014 * drift(t, 24)))
        wire = np.sin(p) + .49 * np.sin(2.079*p) * np.exp(-7*t)
        wire += .22 * np.sin(3.56*p) * np.exp(-17*t)
        ship.place(15.55 + delay, .117 * wire * np.exp(-5.9*t) * edges(t, .002, .06), pan, .81)
    for delay in (.121, .142, .216, .334, .526):
        strike(ship, 15.55 + delay, rng.uniform(235, 594), .26, .143 - .18 * delay, .64 - 2*delay)


def sparks(ship, at, length, pan):
    # Irregular micro-arcs, each with a hard tick and a brief conducting gap.
    t = clock(length)
    gap = np.zeros_like(t)
    i = 0
    while i < len(t):
        n = min(len(t) - i, int(rng.uniform(.001, .014) * SR))
        gap[i:i+n] = rng.uniform(.4, 1.) * np.exp(-np.arange(n) * 2.7 / n)
        i += n + int(rng.uniform(.0004, .01) * SR)
    air = noise(t, 2230, 11830) + .51 * noise(t, 710, 2100)
    arc = air * gap + .24 * noise(t, 1150, 4630) * (1 + np.sin(TAU * 127 * t))
    ship.place(at, .18 * arc * edges(t, .00025, .03), pan + .11 * drift(t, 37), .28)


def leak(ship):
    strike(ship, 16.4, 238, .17, .14, -.67)
    t = clock(2.6)
    pressure = edges(t, .047, .45) * (1 - .31 * t / 2.6 + .15 * drift(t, 8))
    hiss = .054 * noise(t, 1220, 5300) + .026 * noise(t, 5300, 9540)
    hiss += .044 * noise(t, 384, 1220) + .019 * noise(t, 2370, 2550)
    ship.place(16.4, pressure * hiss, -.73 + .29 * rise(t, .1, 2.3), .32)
    ship.place(16.416, pressure * .028 * noise(t, 605, 2460), .33, .52)


def shear(ship, at, length, hz, gain, pan, end_pan, bolts):
    strike(ship, at, hz, 1.18, .82 * gain, pan, .29)
    strike(ship, at + .026, hz * 2.61, .53, .44 * gain, pan * .63, .68)
    # A tear travels between sections. Fasteners part in clusters, driving
    # both the hard, close edge and the lower, much longer sound in the frame.
    t = clock(length)
    u = t / length
    path = pan + (end_pan - pan) * rise(u, 0, .91)
    chatter = np.zeros_like(t)
    for fraction in np.sort(rng.uniform(.018, .83, bolts)):
        i = round(fraction * len(t))
        bite = rng.uniform(.42, 1.)
        chatter[i:] += bite * np.exp(-t[:len(t)-i] / rng.uniform(.009, .04))
        strike(ship, at + t[i], rng.uniform(155, 580), rng.uniform(.11, .41),
               gain * .24 * bite, path[i], .55)
    force = (.21 + chatter) * noise(t, 135, 3940)
    grit = .13 * force + .16 * frame_modes(force, hz * 2.5, 16)
    grit += .19 * noise(t, 46, 164) * (.8 + .35 * drift(t, 26))
    ship.place(at, gain * grit * edges(t, .014, .33 * length), path, .68)
    strike(ship, at + .76 * length, hz * 1.21, .86, .37 * gain, end_pan, .18)


def build():
    ship = Vessel()
    engine(ship)
    cabin(ship)
    # Start, duration, bending frequency, pressure, initial pan, displacement.
    for bend in ((.58, 4.28, 71, .068, .47, -.65), (4.36, 3.32, 113, .064, -.68, .55),
                 (6.59, 2.25, 53, .111, .38, -.86), (8.91, 2.62, 91, .105, .78, -.49),
                 (10.44, 3.75, 59, .121, -.78, 1.13), (12.94, 1.64, 169, .07, .37, .45),
                 (13.92, 1.86, 96, .172, -.54, 1.34), (15.01, .62, 222, .092, .6, .23),
                 (16.32, 3.21, 68, .105, .64, -.54), (18.37, 2.35, 89, .176, -.76, .59),
                 (19.68, 2.18, 48, .224, .21, .61), (20.85, 1.68, 136, .183, .65, -1.44),
                 (21.46, 1.64, 61, .251, -.43, .56), (22.39, 1.5, 104, .069, -.76, .64)):
        strain(ship, *bend)
    warning(ship)
    # Valve closures and joint releases follow src/physics/events.hpp.
    rcs(ship, 11.2, .36, -.78, .165)
    rcs(ship, 12.7, .29, .79, .158)
    rcs(ship, 14.1, .48, -.47, .188)
    antenna(ship)
    sparks(ship, 16.2, .126, .71)
    sparks(ship, 17.7, .192, -.73)
    sparks(ship, 19.25, .156, .45)
    leak(ship)
    shear(ship, 20.35, .59, 69, .76, -.78, .19, 8)
    shear(ship, 21.3, .74, 55, .98, .81, -.58, 13)
    shear(ship, 22.15, .63, 44, 1.25, -.74, .84, 18)
    strike(ship, 22.42, 61, .85, .41, -.31, .09)
    return ship.listen()


def loudness(audio):
    # BS.1770 K weighting at 48 kHz, stereo, 400 ms blocks at 100 ms hops.
    k = np.array([[1.53512486, -2.69169619, 1.19839281, 1., -1.69065929, .73248077],
                  [1., -2., 1., 1., -1.99004745, .99007225]])
    y = signal.sosfilt(k, audio)
    power = np.sum(y.reshape(2, -1, SR // 10) ** 2, axis=(0, 2)) / (SR // 10)
    power = np.concatenate((power, np.zeros((TOTAL - CUT) // (SR // 10))))
    blocks = np.convolve(power, np.full(4, .25), 'valid')
    blocks = blocks[blocks > 10 ** ((-70 + .691) / 10)]
    blocks = blocks[blocks > .1 * np.mean(blocks)]
    return -.691 + 10 * np.log10(np.mean(blocks))


def gain_curve(audio, gain):
    hop = audio.shape[1] // len(gain)
    centers = np.arange(len(gain)) * hop + .5 * (hop - 1)
    audio *= np.interp(np.arange(audio.shape[1]), centers, gain)


def master(audio):
    audio = band(audio, 21, 16_500, order=3)
    mid = .5 * (audio[0] + audio[1])
    hp = signal.butter(2, 96, 'highpass', fs=SR, output='sos')
    side = signal.sosfiltfilt(hp, .5 * (audio[0] - audio[1]))
    audio[0], audio[1] = mid + side, mid - side
    # Nothing with a time response follows this fade, including room tails.
    audio *= edges(clock(25), .105, .042)
    # Linked soft-knee compression on short-term energy, preserving the quiet
    # interval between the engine stopping and the contactor opening.
    power = np.mean(audio.reshape(2, -1, SR // 200) ** 2, axis=(0, 2))
    load = ndimage.gaussian_filter1d(power, 6) / np.mean(power)
    gain_curve(audio, (1 + load * load) ** -.105)
    audio *= 10 ** ((-17.5 - loudness(audio)) / 20)

    # Linked peak control: look ahead 5 ms, then release over ~65 ms. Check
    # intersample peaks separately to leave margin for subsequent AAC encoding.
    ceiling = 10 ** (-2.25 / 20)
    peaks = np.max(np.abs(audio.reshape(2, -1, SR // 1000)), axis=(0, 2))
    reduction = np.log(np.maximum(1., peaks / ceiling))
    reduction = ndimage.maximum_filter1d(reduction, 11)
    release = np.exp(-1 / 65)
    for i in range(1, len(reduction)):
        reduction[i] = max(reduction[i], reduction[i-1] * release)
    gain_curve(audio, np.exp(-ndimage.gaussian_filter1d(reduction, 1.5)))
    peak = 0.
    for channel in audio:
        up = signal.resample_poly(channel, 4, 1, window=('kaiser', 8.6))
        peak = max(peak, up.max(), -up.min())
        del up
    trim = min(1., ceiling / peak)
    audio *= trim
    print(f'Master: {loudness(audio):.2f} LUFS-I, {20*np.log10(peak*trim):.2f} dBTP (4x), '
          f'{20*np.log10(np.max(np.abs(audio))):.2f} dBFS sample peak')
    for start, stop in ((0, 5), (5, 8), (8, 15.55), (15.55, 20.35), (20.35, 22.4), (22.4, 25)):
        part = audio[:, round(start*SR):round(stop*SR)]
        print(f'  {start:5.2f}-{stop:5.2f} s: {20*np.log10(rms(part)):6.2f} dBFS RMS')
    return audio


def write_wav(path, audio):
    dither = np.random.default_rng(SEED + 1)
    with wave.open(path, 'wb') as out:
        out.setparams((2, 3, SR, TOTAL, 'NONE', 'not compressed'))
        for i in range(0, CUT, SR):
            x = audio[:, i:i+SR].T.ravel()
            tpdf = dither.random(len(x)) - dither.random(len(x))
            pcm = np.rint(x * (1 << 23) + tpdf * (x != 0)).astype('<i4')
            out.writeframesraw(pcm.view(np.uint8).reshape(-1, 4)[:, :3].tobytes())
        out.writeframesraw(bytes((TOTAL - CUT) * 6))
    print(f'{path}: PCM24 stereo, {SR} Hz, {TOTAL} frames, {TOTAL/SR:.3f} s; '
          f'digital silence from frame {CUT} ({CUT/SR:.3f} s), seed={SEED}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', metavar='OUTPUT.wav')
    write_wav(parser.parse_args().output, master(build()))
