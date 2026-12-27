# Contort — ordre de réalisation

[Mesures et réserves](measurements/README.md) · [Critères R1 à R12](SPEC.md)

## État au 27 décembre 2026

| Lot | État observé |
|---|---|
| C01 | Build local validé. Suivi dans [GitHub Actions](https://github.com/sybianca/contort/actions). |
| C02 | Vérifié en local, y compris le témoin mobile indépendant et les balayages extrêmes. |
| C03 | Vérifié en local. Les pertes pendant le fondu global sur basse tenue sont quantifiées. |
| C04 | Conversion implémentée, retard mesuré à 84 trames et 24 comparaisons statiques conformes. La qualification temps réel reste ouverte à cause des dépassements R9. |
| C05 | Moteurs dynamiques, Tone, DC, Auto Gain et transitions intégrés. Comparaisons R4 et tests R5/R7 moteur réussis. Les 20 extraits R11 sont préparés. |
| C06 | Ducking intégré. R3/R6 réussis, sorties Low et Full à Mix 0 et 100 rendues avec déconnexion et reconnexion. |
| C07 | Plugin VST3, AUv2, CLAP universel, 39 paramètres, état, presets, A/B, Link, undo. Tests et validateurs locaux réussis. Recette préliminaire réussie dans Live et Reaper. Reste de R10 et CI distante à faire. |
| C08 | Éditeur Studio intégré, jugé fonctionnel en hôte. Clavier, lecteur d’écran et mesure R9 avec interface à vérifier. |
| C09 | En cours. Six presets, lecteur A/B et mesures Auto Gain disponibles. Voir la [matrice R1–R12](MATRICE.md). |

La réserve R9 reste ouverte et bloque la clôture formelle de C04. C07 et C08 ont été autorisés malgré elle. Aucun seuil n’a été assoupli. Détail dans [HANDOFF](HANDOFF.md).

## Critères de sortie

| Lot | Dépend de | Travail et condition de fin |
|---|---|---|
| C01 Socle | Aucune | Appliquer AGPL-3.0-only au code du projet. Figer CMake, C++20, Catch2 et notices. Construire engine sans JUCE, générateurs déterministes, export WAV et banc de temps. CI verte sur trois OS, deux architectures Mac. |
| C02 Trois voies | C01 | Comparer LR4 compensé et témoin passe-tout fixe puis mobile. Livrer courbes d’amplitude, phase et résidus R1, contraintes de coupure R7 respectées. |
| C03 Parallèle | C02 | Prototype identité avec délai injecté puis clip simple. Vérifier les neuf couples de Mix, Solo, bypass et transition vers le signal brut. R2 et R3 passent avec délai synthétique, creux de transition documenté. |
| C04 Conversion | C03 | Prototyper les filtres candidats sur les quatre lois de transfert, produire tableau réjection, alias, D mesuré et CPU par mode. Rejouer R2–R4 et R9 moteur. Confirmer D = 84 échantillons par mesure avant de figer les filtres. |
| C05 Timbres | C04 | Ajouter états, DC, Tone, Auto Gain, transitions et sécurité numérique. R4, R5, R7 passent, fichiers d’écoute R11 prêts avec trims consignés. |
| C06 Kick | C05 | Brancher détecteurs et commandes synchronisées. Livrer rendus Low/Full à Mix 0 et 100, auxiliaire coupé puis rétabli, R3 et R6 verts. |
| C07 Hôte | C06 | Figer identités, dépendances JUCE et CLAP, table des ID, bus, état, Link et gestes. Tester sans éditeur final. R8 passe, compensation et séparation des instances R10 vérifiées. |
| C08 Éditeur | C07 | Reprendre [Studio](ui/studio.html). Intégrer panneaux, transfert partagé, indicateur de réduction, FFT bornée, presets et accessibilité. R12 et R9 avec interface passent. |
| C09 Recette | C08 | Préparer Init, Under the Kick et réglages voix, batterie, bus, mix. Écoutes humaines R11, validateurs et sessions R10 sur Mac, builds et validations VST3/CLAP Windows et Linux. Publier matrice R1–R12 avec versions, limites et décisions restantes. |
