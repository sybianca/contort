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
| 14 | Charge CPU à 48 kHz / 128, ×4, fenêtre ouverte puis fermée ; bascules ×4/×8 à 192 kHz par blocs de 32, 128 puis 512, 60 s chacun dans Live et Reaper. Relever format, tampon réel, charge, décrochages et état de l’éditeur | Pas de craquement (réserve R9) |
| 15 | Écoute R11 : `python3 tools/listen.py …` (voir README) | ≥ 15 identifications sur 20 |

## C09 — presets et écoutes

Le menu Factory conserve Init et Under the Kick aux deux premières positions. Under the Kick attend une grosse caisse sur l’entrée auxiliaire. Pour les huit ajouts, désactiver le verrou Mix avant l’essai. Rappeler chaque preset, passer en bypass, puis sauver et rouvrir le projet avec l’éditeur fermé. Vérifier le nom, les trois bandes, le mix global, le niveau de sortie et l’absence de saut à la reprise.

| Preset | Intention à vérifier à l’oreille | Mix global | Output |
|---|---|---:|---:|
| Vocal Presence | Avancer le médium sans durcir les sifflantes | 72 % | −7,4 dB |
| Drum Punch | Renforcer le corps de la caisse claire sans perdre l’attaque du kick | 64 % | −5,8 dB |
| Bus Glue | Donner de la densité au groupe sans masquer le grave | 58 % | −0,4 dB |
| Mix Polish | Éclaircir légèrement le haut du mix sans fatiguer à l’écoute | 48 % | −0,9 dB |
| Sub Growl | Garder le fondamental de basse stable et faire ressortir ses harmoniques | 84 % | −2,5 dB |
| Room Crush | Densifier le médium de la batterie en parallèle sans rendre les cymbales agressives | 55 % | −3,7 dB |
| Pocket Radio | Resserrer la voix entre 360 Hz et 3,1 kHz pour un contraste de section | 100 % | −3,2 dB |
| Velvet Fuzz | Ajouter du grain dans les médiums du bus en conservant le grave | 60 % | −5,3 dB |

Les huit réglages utilisent une compensation fixe avec Auto Gain désactivé. Les [mesures](measurements/factory.csv) portent sur dix secondes de signal synthétique par preset à 48 kHz. Le processeur est préparé après rappel, par blocs de 128, avec retrait des 84 échantillons de latence. L’écart intégré est nul à la résolution de 0,1 LU sur ces huit paires. Le niveau peut varier sur d’autres sources ou avec le mix verrouillé.

Pour régénérer le lecteur autonome et les mesures avec Python 3 et FFmpeg depuis la racine du dépôt, après compilation Release sur Mac, utiliser les commandes ci-dessous. La deuxième commande est utile uniquement si les références de R11 manquent.

```sh
python3 tools/factory.py build/macos-release/tests/plugin/contort-plugin-tests build/factory
python3 tools/listen.py build/macos-release/contort-render build/listening
python3 tools/autogain.py build/macos-release/contort-render build/listening build/autogain
```

Ouvrir `build/factory/Contort-AB.html` dans le navigateur pour commuter entre entrée et preset. Pour le test aveugle R11, utiliser séparément `build/listening/listen.html`. Consigner le score par auditeur et les éventuelles confusions entre les quatre types.

### Mesure R11 de l’Auto Gain

Le moteur ×4 applique Saturation à +6 dB, Character 35 sur les trois bandes, Mix plein et gains manuels neutres. Pour chaque référence, une première lecture de dix secondes amorce les filtres et la correction. La deuxième lecture est mesurée en LUFS intégrés avec et sans correction. Sur la batterie, comparer le facteur de crête stéréo des 100 premières millisecondes de chacune des vingt frappes espacées de 500 ms. Le [relevé](measurements/autogain.csv) donne un écart maximal de 0,1 LU face à l’entrée et une variation maximale du facteur de crête de 0,0652 dB entre les rendus avec et sans correction.
