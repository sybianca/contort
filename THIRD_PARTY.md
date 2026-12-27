# Dépendances

Versions reprises de Confine (ADR 0001 de Confine) et figées dans ce dépôt. Aucune dépendance envers un chemin local de Confine.

| Dépendance | Version | Révision | Licence | Usage |
|---|---|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.7 | `ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a` (sous-module libs/JUCE) | AGPL-3.0 | Plugin et interface, jamais engine/ |
| VST3 SDK | 3.8.0 | fourni par JUCE | MIT | Format VST3 |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | main | `cacbc07d54a86f35c2c4430ab37cdb57b6b746da` (sous-module) | MIT | Format CLAP |
| clap | 1.2.10 | `195b42a004144fab0b3cf95e9c067187d15365b7` (sous-module imbriqué) | MIT | Format CLAP |
| clap-helpers | — | `a380c978f429103e08afc1d17e9efbf3e3c96ee2` (sous-module imbriqué) | MIT | Format CLAP |
| [Catch2](https://github.com/catchorg/Catch2/tree/08092139210881f01a34e60c5f2fd6afa0ea4024) | 3.16.1 | fichiers amalgamés amont inchangés, third_party/catch2 | [BSL-1.0](third_party/catch2/LICENSE.txt) | Tests uniquement |
| IBM Plex Sans | 2.0.0 | ui/fonts/*.ttf | [OFL-1.1](docs/licenses/ibm-plex-sans-OFL.txt), copyright IBM | Embarquée dans le plugin |

Hors distribution :

- Maquettes — IBM Plex Sans, Fontsource 5.3.1, OFL-1.1. Notice incluse dans chaque HTML.
- Mesures hors ligne — FFmpeg local (ebur128, astats, volume), non distribué. Références audio synthétisées par les outils du projet.
- Conception des FIR — SciPy 1.13.1 (BSD-3-Clause), signal.remez. Constantes et méthode dans engine/Oversampler.h.

Code adapté de Confine (AGPL-3.0-only, même auteur, copié et non lié) : ui/Fonts.*, cmake/*.cmake, tests/check_spdx.cmake, tests/plugin/rt_interpose.*, et la conception de plugin/ParameterSet, CompareSlots, EditHistory, PresetStore.

`git submodule update --init --recursive` après un clone.
