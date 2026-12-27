# Dépendances

- Tests uniquement — [Catch2](https://github.com/catchorg/Catch2/tree/08092139210881f01a34e60c5f2fd6afa0ea4024) 3.16.1, fichiers amalgamés amont inchangés et [licence BSL-1.0](third_party/catch2/LICENSE.txt). Inclusion locale pour permettre les builds hors ligne.
- Maquettes uniquement — IBM Plex Sans, Fontsource 5.3.1, OFL-1.1, copyright IBM. Notice incluse dans chaque HTML.
- Mesures hors ligne uniquement — FFmpeg local, filtres ebur128, astats et volume. Exécutable externe non distribué. Les références audio sont synthétisées par les outils du projet.
- Conception des FIR uniquement — SciPy 1.13.1 (BSD-3-Clause), signal.remez. Les constantes générées et la méthode figurent dans engine/Oversampler.h. Aucune dépendance SciPy à la compilation ou à l’exécution.
