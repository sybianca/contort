#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail
build=$(realpath "${1:-build/linux-release}")
cd "$(dirname "$0")/.."
"${CXX:-c++}" -std=c++20 -O2 -Ilibs/clap-juce-extensions/clap-libs/clap/include \
    -Ilibs/JUCE/modules/juce_audio_processors_headless/format_types/VST3_SDK \
    tools/LinuxSmoke.cpp -ldl -o "$build/contort-discovery"
plugins="$build/plugin/Contort_artefacts/Release"
"$build/contort-discovery" clap "$plugins/CLAP/Contort.clap"
"$build/contort-discovery" vst3 "$plugins"/VST3/Contort.vst3/Contents/*-linux/Contort.so
