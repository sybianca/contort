# Contort — Multiband Distortion

Moteur stéréo C++20 sous [AGPL-3.0-only](LICENSE), autonome et testable hors hôte. Le plugin se construit en VST3, AUv2 et CLAP, avec l’éditeur Studio. La [matrice de recette](docs/MATRICE.md) distingue les résultats automatisés et les essais en station restants. Reprise du développement : [HANDOFF](docs/HANDOFF.md).

## Plugin

Sous-modules requis (JUCE, clap-juce-extensions).

```sh
git submodule update --init --recursive
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
scripts/validate-macos.sh
```

Sur macOS la compilation installe les trois formats dans `~/Library/Audio/Plug-Ins/` avec une signature locale. `-DCONTORT_INSTALL_PLUGINS=OFF` l’évite. Configurations CMake `linux-release` et `windows-release` pour les autres systèmes. [Recette manuelle](docs/RECETTE.md).

## Presets et écoute

Le menu Factory contient Init, Under the Kick (sidechain externe), Vocal Presence, Drum Punch, Bus Glue, Mix Polish, Sub Growl, Room Crush, Pocket Radio et Velvet Fuzz. Les huit derniers utilisent une compensation de niveau fixe. La [recette C09](docs/RECETTE.md#c09--presets-et-écoutes) explique comment générer le lecteur A/B autonome, reproduire les mesures et préparer le test aveugle R11.

## Construire et vérifier le moteur seul

CMake ≥ 3.24, Ninja et compilateur C++20. Catch2 est inclus. Sans les sous-modules, seuls le moteur, les outils et leurs tests sont construits, sans dépendance envers Confine.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
build/contort-response > build/response.csv
build/contort-reference > build/reference.csv
build/contort-reference --dynamic > build/dynamic.csv
build/contort-bench engine > build/short.csv
build/contort-bench engine-full > build/engine.csv
python3 tools/check_cpu.py build/engine.csv
```

L’étude facultative des autres filtres se reproduit avec `python3 tools/filters.py > build/filters.csv` si NumPy et SciPy sont installés. La commande longue traite 36 combinaisons de 60 secondes audio chacune avec changement de qualité et de moteur. Les modes `cpu`, `full` et `alias` conservent le banc statique C04. Le contrôle Python renvoie un code non nul si un seul bloc manque son échéance. Mesurer sur une machine au repos, séparément de la compilation.

## Intégration continue

Les pushs sur main et les pull requests lancent les [contrôles rapides](.github/workflows/ci.yml) sous Linux, sans sous-modules : en-têtes et tous les tests du moteur. `bash tools/quick-check.sh` fait de même en local.

[Portability](.github/workflows/portability.yml) compile le plugin et passe tous les tests sur macOS arm64 et x86_64, Windows et Linux, puis auval sur Mac. Exécution chaque nuit à 02:37 UTC, sur les tags `v*`, ou à la demande pour une plateforme depuis **Actions → Run workflow**.

## Écouter et rendre

```sh
build/contort-render build/probe.wav
build/contort-kick build/kick
python3 tools/listen.py build/contort-render build/listening
```

Dans `build/kick`, comparer Low-100 et Full-100, puis Low-0 et Full-0. Le kick est une commande isolée sur le canal gauche de key.wav. On entend seulement la basse et ses composantes médium et aiguë dans les quatre rendus. La commande disparaît de 2 à 4 s. Le CSV donne la réduction toutes les millisecondes.

La campagne d’écoute demande Python 3 et FFmpeg dans PATH. Ouvrir ensuite [la page d’écoute locale](build/listening/listen.html) dans un navigateur. Les vingt essais sont tirés sans remise. Le résultat reste local et disparaît à la fermeture de la page. Utiliser uniquement les fichiers suffixés `_trimmed.wav` pour la comparaison. Les fichiers de mesure bruts en virgule flottante peuvent dépasser 0 dBFS. Baisser le volume avant toute écoute.

Pour traiter un fichier, utiliser une entrée WAV PCM16 stéréo, 48 kHz, dix minutes maximum. Le second exemple utilise une piste auxiliaire du même format. Sa fin équivaut à une déconnexion.

```sh
build/contort-render input.wav output.wav Overdrive
build/contort-render input.wav pumped.wav Saturation kick.wav Low
```

Choisir Saturation, Overdrive, Distortion ou Fuzz. Le réglage de comparaison applique le même moteur aux trois bandes, Drive +12 dB, Character 50 %, Mix 100 %, qualité ×4. Avec auxiliaire, Duck 12 dB, Attack 5 ms, Release 180 ms, Target Low ou Full. Écriture WAV stéréo Float32 de même durée, décalage de 84 échantillons compensé. Aucun limiteur en sortie.

[Mesures](docs/measurements/README.md) · [Architecture](docs/ARCHITECTURE.md) · [Spécification](docs/SPEC.md) · [Studio](docs/ui/studio.html) · [Backlog](docs/BACKLOG.md) · [Dépendances](THIRD_PARTY.md)
