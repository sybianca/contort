# SPDX-License-Identifier: AGPL-3.0-only
"""Offline candidate screening. Requires NumPy and SciPy, not used at runtime."""
import csv
import sys
import time
import numpy as np
from scipy import signal

FS = 48000


def halfband(n):
    taps = signal.remez(n, [0, .225, .275, .5], [1, 0],
                        fs=1, maxiter=100, grid_density=64)
    taps = .5 * (taps + taps[::-1])
    taps[::2] = 0
    taps[n // 2] = .5
    return taps


def process(x, stages, shape):
    for h in stages:
        if h.ndim == 1:
            x = signal.upfirdn(2 * h, x, up=2)
        else:
            padded = np.zeros(2 * len(x))
            padded[::2] = 2 * x
            x = signal.sosfilt(h, padded)
    x = shape(x)
    for h in reversed(stages):
        if h.ndim == 1:
            x = signal.upfirdn(h, x, down=2)
        else:
            x = signal.sosfilt(h, x)[::2]
    return x


def rejection(h):
    response = signal.freqz if h.ndim == 1 else signal.sosfreqz
    _, spectrum = response(h, worN=np.linspace(.55*np.pi, np.pi, 16385))
    return -20*np.log10(np.max(np.abs(spectrum)))


def alias(y, hz):
    spec = np.fft.rfft(y[-FS:])
    carrier = abs(spec[hz])
    spec[::hz] = 0
    return 20*np.log10(np.linalg.norm(spec)/carrier)


def measure(name, stages):
    impulse = np.zeros(16384)
    impulse[0] = 1.
    ir = process(impulse, stages, lambda x: x)[:len(impulse)]
    peak = np.argmax(abs(ir))
    frequency = np.fft.rfftfreq(len(ir))
    keep = frequency <= 18000/FS
    angle = 2*np.pi*frequency[keep]
    wet = np.fft.rfft(ir)[keep] * np.exp(1j*peak*angle)
    delay = -np.gradient(np.unwrap(np.angle(wet)), angle)
    mixed = (1+wet)/2
    # Compare only the middle second, after transients and before FIR tails.
    t = np.arange(3*FS)/FS
    def fuzz(x):
        return np.tanh(12 * 10**(.6) * x + .6) - np.tanh(.6)
    values = []
    for hz in (997, 7001):
        tone = 10**(-.3)*np.sin(2*np.pi*hz*t)
        values.append(alias(process(tone, stages, fuzz)[FS:2*FS], hz))
    timings = []
    for _ in range(3):
        start = time.process_time()
        process(tone, stages, fuzz)
        timings.append((time.process_time()-start)*1e9/len(tone))
    metrics = [min(map(rejection, stages)), np.ptp(delay),
               np.max(np.abs(20*np.log10(abs(wet)))), np.min(20*np.log10(abs(mixed))),
               np.sum(ir[:peak]**2)/np.sum(ir**2), *values, min(timings)]
    return [name, 2**len(stages), peak, *[f"{v:.8g}" for v in metrics]]


if __name__ == "__main__":
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["design", "factor", "peak_samples_unpadded", "min_stage_rejection_db",
                     "group_delay_spread_samples", "max_abs_passband_db", "min_mix50_db",
                     "energy_fraction_before_peak", "fuzz_997_dBc", "fuzz_7001_dBc",
                     "scipy_ns_per_frame"])
    iir = signal.iirdesign(.45, .55, .01, 82, ftype="ellip", output="sos")
    for design, bank in [("129/65/33", [halfband(n) for n in (129,65,33)]),
                         ("193/97/49", [halfband(n) for n in (193,97,49)]),
                         ("97/97/97", [halfband(97)]*3), ("elliptic", [iir]*3)]:
        for depth in (1, 2, 3):
            writer.writerow(measure(design, bank[:depth]))
