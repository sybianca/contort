# SPDX-License-Identifier: AGPL-3.0-only
"""Render C09 factory settings through the processor, with no external gain trim."""
import base64
import json
import csv
import shutil
import os
from pathlib import Path
import subprocess
import sys

from listen import measure_lufs, measure_peak, synthesize, write_pcm16

if len(sys.argv) != 3:
    raise SystemExit("Usage: python3 tools/factory.py contort-plugin-tests output-directory")
root = Path(sys.argv[2]).resolve()
names = {"voice": "Vocal Presence", "drums": "Drum Punch", "bus": "Bus Glue", "mix": "Mix Polish"}
sources = {"growl": "bass", "crush": "drums", "radio": "voice", "fuzz": "bus"}
names.update({"growl": "Sub Growl", "crush": "Room Crush", "radio": "Pocket Radio", "fuzz": "Velvet Fuzz"})
for signal in names:
    folder = root / signal
    folder.mkdir(parents=True, exist_ok=True)
    source = sources.get(signal, signal)
    if source != signal and source in names:
        shutil.copyfile(root / source / "input.wav", folder / "input.wav")
    else:
        write_pcm16(folder / "input.wav", synthesize(source))

subprocess.run([sys.argv[1], "[.factory-render]"], check=True,
               env=dict(os.environ, CONTORT_FACTORY_DIR=str(root)))
with (root / "factory.csv").open("w", newline="") as stream:
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(["signal", "preset", "input_lufs", "preset_lufs", "delta_lu", "peak_dbfs"])
    for signal, preset in names.items():
        folder = root / signal
        before = measure_lufs("ffmpeg", folder / "input.wav")
        after = measure_lufs("ffmpeg", folder / "preset.wav")
        peak = measure_peak("ffmpeg", folder / "preset.wav")
        writer.writerow([sources.get(signal, signal), preset, before, after, round(after - before, 2), round(peak, 2)])
print((root / "factory.csv").read_text())

# Inline the pairs so the listening page also works offline via file://.
notes = [
    "Voix · Overdrive dans le médium, coupures à 180 Hz et 5,2 kHz.",
    "Batterie · Distortion dans le grave, Overdrive sur les médiums.",
    "Bus · Saturation douce sur les trois bandes, mix global à 58 %.",
    "Mix · Médium légèrement poussé, mix global à 48 %.",
    "Basse · Grave sec sous 105 Hz, distorsion sur les harmoniques.",
    "Batterie · Distortion en parallèle, Fuzz filtré sur les cymbales.",
    "Voix · Bande médiane de 360 Hz à 3,1 kHz avec Overdrive.",
    "Bus · Fuzz assombri au centre, saturation légère aux extrémités.",
]
pairs = []
for (signal, name), note in zip(names.items(), notes):
    tracks = [base64.b64encode((root / signal / file).read_bytes()).decode("ascii")
              for file in ("input.wav", "preset.wav")]
    pairs.append(dict(name=name, note=note, audio=tracks))
template = Path(__file__).with_suffix(".html").read_text(encoding="utf-8")
(root / "Contort-AB.html").write_text(template.replace("/*PAIRS*/[]", json.dumps(pairs)), encoding="utf-8")
