# SPDX-License-Identifier: AGPL-3.0-only
"""Render synthetic listening references and loudness-match Contort engine output."""

import array
import math
import os
import pathlib
import re
import shutil
import subprocess
import sys
import wave


SAMPLE_RATE = 48000
SECONDS = 10
FRAMES = SAMPLE_RATE * SECONDS
TYPES = ("Saturation", "Overdrive", "Distortion", "Fuzz")
STIMULI = ("bass", "voice", "drums", "bus", "mix")


def note_frequency(frame, offsets):
    position = frame / SAMPLE_RATE
    step = int(position / 1.25) % len(offsets)
    return 55.0 * (2.0 ** (offsets[step] / 12.0))


def synthesize(kind):
    """Return deterministic synthetic left/right float arrays, with no source audio."""
    left = array.array("d", [0.0]) * FRAMES
    right = array.array("d", [0.0]) * FRAMES

    if kind == "bass":
        offsets = (0, 5, -2, 7, 0, 3, -5, 5)
        phase_l = phase_r = 0.0
        for n in range(FRAMES):
            freq = note_frequency(n, offsets)
            phase_l += 2.0 * math.pi * freq / SAMPLE_RATE
            phase_r += 2.0 * math.pi * (freq * 1.004) / SAMPLE_RATE
            pulse = 0.76 + 0.24 * math.sin(2.0 * math.pi * 0.23 * n / SAMPLE_RATE)
            x_l = pulse * (math.sin(phase_l) + 0.28 * math.sin(2 * phase_l) + 0.12 * math.sin(3 * phase_l))
            x_r = pulse * (math.sin(phase_r) + 0.23 * math.sin(2 * phase_r) + 0.10 * math.sin(3 * phase_r))
            left[n], right[n] = x_l, x_r

    elif kind == "voice":
        phase_l = phase_r = 0.0
        vowels = ((700.0, 1200.0, 2600.0), (400.0, 2100.0, 2900.0), (320.0, 900.0, 2200.0))
        for n in range(FRAMES):
            t = n / SAMPLE_RATE
            phrase = (t % 2.0) < 1.72
            phrase_envelope = (0.72 + 0.28 * math.sin(2.0 * math.pi * 3.1 * t)) if phrase else 0.0
            vowel = vowels[int(t / 1.3) % len(vowels)]
            f0 = 122.0 + 14.0 * math.sin(2.0 * math.pi * 0.37 * t)
            phase_l += 2.0 * math.pi * f0 / SAMPLE_RATE
            phase_r += 2.0 * math.pi * (f0 * 1.006) / SAMPLE_RATE
            x_l = x_r = 0.0
            for harmonic in range(1, 25):
                frequency = f0 * harmonic
                formant = sum(math.exp(-0.5 * ((frequency - center) / (center * 0.13)) ** 2) for center in vowel)
                amplitude = formant / harmonic
                x_l += amplitude * math.sin(harmonic * phase_l)
                x_r += amplitude * math.sin(harmonic * phase_r)
            left[n], right[n] = phrase_envelope * x_l, phrase_envelope * x_r

    elif kind == "drums":
        noise = 0x13579BDF
        kick_phase = 0.0
        for n in range(FRAMES):
            t = n / SAMPLE_RATE
            beat = t % 0.5
            kick = 0.0
            if beat < 0.19:
                freq = 42.0 + 105.0 * math.exp(-beat * 30.0)
                kick_phase += 2.0 * math.pi * freq / SAMPLE_RATE
                kick = math.exp(-beat * 19.0) * math.sin(kick_phase)
            snare_phase = (t - 0.25) % 1.0
            snare = (math.exp(-snare_phase * 30.0) * math.sin(2.0 * math.pi * 185.0 * snare_phase)
                     if snare_phase < 0.16 else 0.0)
            noise = (1664525 * noise + 1013904223) & 0xFFFFFFFF
            white = (noise / 2147483648.0) - 1.0
            hat_phase = t % 0.25
            hat = white * math.exp(-hat_phase * 100.0) if hat_phase < 0.08 else 0.0
            left[n] = 0.9 * kick + 0.42 * snare + 0.12 * hat
            right[n] = 0.82 * kick + 0.38 * snare - 0.11 * hat

    elif kind == "bus":
        phases_l = [0.0] * 8
        phases_r = [0.0] * 8
        frequencies = (55.0, 110.0, 165.0, 220.0, 330.0, 495.0, 990.0, 1980.0)
        weights = (0.45, 0.24, 0.18, 0.14, 0.10, 0.08, 0.055, 0.035)
        for n in range(FRAMES):
            x_l = x_r = 0.0
            for i, (frequency, weight) in enumerate(zip(frequencies, weights)):
                phases_l[i] += 2.0 * math.pi * frequency / SAMPLE_RATE
                phases_r[i] += 2.0 * math.pi * (frequency * (1.0 + 0.0007 * (i + 1))) / SAMPLE_RATE
                x_l += weight * math.sin(phases_l[i])
                x_r += weight * math.sin(phases_r[i])
            modulation = 0.84 + 0.16 * math.sin(2.0 * math.pi * 0.11 * n / SAMPLE_RATE)
            left[n], right[n] = modulation * x_l, modulation * x_r

    elif kind == "mix":
        parts = [synthesize(part) for part in ("bass", "voice", "drums", "bus")]
        for n in range(FRAMES):
            left[n] = 0.50 * parts[0][0][n] + 0.30 * parts[1][0][n] + 0.34 * parts[2][0][n] + 0.34 * parts[3][0][n]
            right[n] = 0.48 * parts[0][1][n] + 0.31 * parts[1][1][n] + 0.32 * parts[2][1][n] + 0.34 * parts[3][1][n]
    else:
        raise ValueError(f"Unknown stimulus: {kind}")

    # Keep a 20 ms edge fade, then set the deterministic input peak to -12 dBFS.
    edge = int(0.020 * SAMPLE_RATE)
    peak = 0.0
    for n in range(FRAMES):
        fade = min(1.0, n / edge, (FRAMES - 1 - n) / edge)
        left[n] *= fade
        right[n] *= fade
        peak = max(peak, abs(left[n]), abs(right[n]))
    scale = (10.0 ** (-12.0 / 20.0)) / max(peak, 1e-12)
    for n in range(FRAMES):
        left[n] *= scale
        right[n] *= scale
    return left, right


def write_pcm16(path, channels):
    samples = array.array("h")
    for l_value, r_value in zip(*channels):
        samples.append(max(-32768, min(32767, int(round(l_value * 32767.0)))))
        samples.append(max(-32768, min(32767, int(round(r_value * 32767.0)))))
    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(2)
        stream.setsampwidth(2)
        stream.setframerate(SAMPLE_RATE)
        stream.writeframes(samples.tobytes())


def run_capture(command):
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            text=True, encoding="utf-8", errors="replace")
    if result.returncode:
        raise RuntimeError(f"Command failed ({result.returncode}): {' '.join(command)}\n{result.stderr}")
    return result.stderr


def measure_lufs(ffmpeg, path):
    log = run_capture([ffmpeg, "-hide_banner", "-nostats", "-i", str(path),
                       "-filter_complex", "ebur128=framelog=verbose", "-f", "null", "-"])
    matches = re.findall(r"^\s*I:\s*([+-]?\d+(?:\.\d+)?|-inf)\s+LUFS\s*$", log, re.MULTILINE)
    if not matches or matches[-1] == "-inf":
        raise RuntimeError(f"ffmpeg ebur128 returned no finite integrated loudness for {path}")
    return float(matches[-1])


def measure_peak(ffmpeg, path):
    log = run_capture([ffmpeg, "-hide_banner", "-nostats", "-i", str(path),
                       "-af", "astats=metadata=0:reset=0", "-f", "null", "-"])
    matches = re.findall(r"Peak level dB:\s*([+-]?\d+(?:\.\d+)?|-inf)", log)
    if not matches or matches[-1] == "-inf":
        raise RuntimeError(f"ffmpeg astats returned no finite peak for {path}")
    return float(matches[-1])


def render(engine, input_path, output_path, type_name):
    output_path = pathlib.Path(output_path)
    output_path.unlink(missing_ok=True)
    command = [str(engine), str(input_path), str(output_path), type_name]
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            text=True, encoding="utf-8", errors="replace")
    if result.returncode:
        raise RuntimeError(f"Engine render failed for {type_name}: {' '.join(command)}\n{result.stderr}")
    if not output_path.is_file() or output_path.stat().st_size == 0:
        raise RuntimeError(f"Engine did not create {output_path}")


def main():
    if len(sys.argv) not in (3, 4) or (len(sys.argv)==4 and sys.argv[3]!="--reuse-inputs"):
        raise SystemExit("Usage: python3 tools/listen.py ENGINE_EXECUTABLE OUTPUT_DIRECTORY [--reuse-inputs]")
    engine = os.path.abspath(sys.argv[1])
    output_root = os.path.abspath(sys.argv[2])
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise SystemExit("ffmpeg was not found on PATH")
    if not os.path.isfile(engine) or not os.access(engine, os.X_OK):
        raise SystemExit(f"Engine executable is missing or not executable: {engine}")
    os.makedirs(output_root, exist_ok=True)

    records = []
    for stimulus in STIMULI:
        folder = os.path.join(output_root, stimulus)
        os.makedirs(folder, exist_ok=True)
        input_path = os.path.join(folder, "input.wav")
        if len(sys.argv)==3:
            write_pcm16(input_path, synthesize(stimulus))
        input_lufs = measure_lufs(ffmpeg, input_path)
        rendered = []
        for type_name in TYPES:
            output_path = os.path.join(folder, f"{type_name}.wav")
            render(engine, input_path, output_path, type_name)
            loudness = measure_lufs(ffmpeg, output_path)
            peak = measure_peak(ffmpeg, output_path)
            rendered.append((type_name, output_path, loudness, peak))

        # A common target per stimulus permits a fair blind comparison. It is
        # bounded by every render's peak headroom, so every applied trim is safe.
        target = min(min(item[2] for item in rendered),
                     min(item[2] - item[3] - 1.0 for item in rendered))
        for type_name, output_path, before, peak in rendered:
            trim_db = target - before
            trimmed_path = os.path.join(folder, f"{type_name}_trimmed.wav")
            run_capture([ffmpeg, "-y", "-hide_banner", "-nostats", "-i", str(output_path),
                         "-af", f"volume={trim_db:.9f}dB", "-c:a", "pcm_f32le", str(trimmed_path)])
            after = measure_lufs(ffmpeg, trimmed_path)
            after_peak = measure_peak(ffmpeg, trimmed_path)
            valid = abs(after - target) <= 0.5 and after_peak <= -0.19
            records.append((stimulus, type_name, input_lufs, before, peak, trim_db,
                            target, after, after_peak, valid))

    csv_path = os.path.join(output_root, "loudness.csv")
    with open(csv_path, "w", encoding="utf-8", newline="") as stream:
        stream.write("stimulus,type,input_lufs,render_lufs,render_peak_dbfs,trim_db,target_lufs,trimmed_lufs,trimmed_peak_dbfs,valid\n")
        for row in records:
            stream.write(",".join((row[0], row[1], *(f"{value:.3f}" for value in row[2:9]), str(row[9]).lower())) + "\n")
    failures = [row for row in records if not row[-1]]
    print(f"Rendered {len(records)} synthetic engine outputs; loudness report: {csv_path}")
    if failures:
        for row in failures:
            print(f"FAIL {row[0]} {row[1]}: target {row[6]:.2f} LUFS, measured {row[7]:.2f} LUFS, peak {row[8]:.2f} dBFS")
        return 1
    shutil.copyfile(pathlib.Path(__file__).with_name("listen.html"), pathlib.Path(output_root) / "listen.html")
    print("All trimmed renders are within ±0.5 LU and below -0.19 dBFS peak.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
