# Recette manuelle — plugin (C07, C08)

Vérifications en hôte et à l’oreille, à réaliser par le propriétaire. Rien ci-dessous n’est considéré comme réussi tant que ce n’est pas fait. Baisser le volume avant tout essai.

Préparation :

```sh
git submodule update --init --recursive
cmake --preset macos-release
cmake --build --preset macos-release
```

La compilation installe dans `~/Library/Audio/Plug-Ins/` : `VST3/Contort.vst3`, `Components/Contort.component`, `CLAP/Contort.clap` (signature locale ad hoc). Relancer le DAW ou rescanner les plugins.

Global Mix à 0 n’annule **pas** la piste d’origine : le signal sec traverse le séparateur trois bandes, dont la somme garde le niveau mais déphase (passe-tout). Seul le Bypass de Contort restitue l’entrée à l’identique.

Hôtes : Ableton Live (VST3, AU), Reaper (VST3, AU, CLAP). Noter hôte, version, format, fréquence et taille de bloc.

| # | Essai | Attendu |
|---|---|---|
| 1 | Charger Contort sur une piste stéréo, dans chaque format | Le plugin s’ouvre, le son passe, fenêtre nette |
| 2 | Charger Contort et Confine dans le même projet | Deux plugins distincts, réglages et presets séparés |
| 3 | Dupliquer la piste : une copie avec Contort et son bouton **Bypass** enfoncé, l’autre sans plugin avec la polarité L et R inversée (Utility) | Silence (compensation de 84 échantillons), dans les trois qualités |
| 4 | Même montage, activer et désactiver Contort par le bouton de l’hôte, puis son Bypass en lecture | Silence avec Bypass, pas de clic au basculement. Noter ce que donne la désactivation par l’hôte |
| 5 | Router un kick vers le sidechain, Source Sidechain, Duck 12 dB | Le grave baisse avec le kick, barre orange, « Sidechain active » |
| 6 | Couper le routage en lecture | Retour au niveau, « No sidechain » ou « No signal » |
| 7 | Automatiser Drive, coupures, Type, Oversampling en lecture | Pas de clic ni de coupure |
| 8 | Link Low et Mid, tirer Drive ; rejouer l’automation enregistrée | Les deux bougent ensemble, pas de double propagation |
| 9 | Preset, A/B, verrou Mix, Undo, sauvegarder le projet, fermer, rouvrir | Tout est restauré |
| 10 | Sauver un preset utilisateur, le rappeler dans une autre instance | Présent sous User, fichier `.contort` dans `~/Library/Audio/Presets/Confine Project/Contort` |
| 11 | Redimensionner de 75 à 200 %, fermer et rouvrir la fenêtre | Proportions conservées, taille restaurée |
| 12 | Navigation au clavier (Tab, flèches, saisie de valeurs) | Tous les contrôles atteignables |
| 13 | Freeze de piste, export hors ligne, puis comparaison au temps réel | Rendus identiques à l’alignement près |
| 14 | Charge CPU à 48 kHz / 128, ×4, fenêtre ouverte puis fermée ; bascules ×4/×8 à 192 kHz | Pas de craquement (réserve R9) |
| 15 | Écoute R11 : `python3 tools/listen.py …` (voir README) | ≥ 15 identifications sur 20 |
