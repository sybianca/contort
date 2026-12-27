# SPDX-License-Identifier: AGPL-3.0-only
"""Measure R11 after a ten-second warm-up on the synthetic listening references."""
import array
import csv
import math
from pathlib import Path
import subprocess
import sys

from listen import measure_lufs, STIMULI, SAMPLE_RATE


def attacks(path):
    raw = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path),
                                   "-f", "f32le", "-"])
    samples = array.array("f", raw)
    if sys.byteorder != "little":
        samples.byteswap()
    if len(samples) != SAMPLE_RATE * 20:
        raise ValueError("Expected 10 s stereo")
    # Kick onsets every half second. Compare the first 100 ms of each hit.
    for start in range(0, len(samples), SAMPLE_RATE):
        window = samples[start:start + SAMPLE_RATE // 5]
        rms = math.sqrt(sum(x*x for x in window) / len(window))
        yield 20 * math.log10(max(map(abs, window)) / rms)


if len(sys.argv) != 4:
    raise SystemExit("Usage: python3 tools/autogain.py contort-render listening-directory output-directory")
out = Path(sys.argv[3])
out.mkdir(parents=True, exist_ok=True)
ok = True
with (out / "autogain.csv").open("w", newline="") as stream:
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(["signal", "input_lufs", "off_lufs", "on_lufs", "delta_lu", "max_attack_crest_change_db"])
    for name in STIMULI:
        source = Path(sys.argv[2]) / name / "input.wav"
        off, on = [out / f"{name}-{mode}.wav" for mode in ("Off", "On")]
        for mode, path in (("Off", off), ("On", on)):
            subprocess.run([sys.argv[1], str(source), str(path), "R11-" + mode], check=True)
        dry, uncorrected, corrected = [measure_lufs("ffmpeg", path) for path in (source, off, on)]
        change = ""
        if name == "drums":
            peak = max(abs(a-b) for a, b in zip(attacks(off), attacks(on)))
            ok &= peak < 1
            change = round(peak, 4)
        delta = round(corrected - dry, 2)
        ok &= abs(delta) <= 2
        writer.writerow([name, dry, uncorrected, corrected, delta, change])
print((out / "autogain.csv").read_text())
sys.exit(0 if ok else 1)
