# ADR 0002 : éditeur Studio (C08)

Statut : appliqué le 27 décembre 2026.

L’éditeur suit [studio.html](../ui/studio.html) en JUCE vectoriel, 1000 × 592, de 75 à 200 %.

## Écarts assumés avec la maquette

- **Glissement des boutons** : vertical et horizontal, 180 px pour la plage (1200 avec Maj), comme Confine. La maquette ne prévoyait que l’horizontal, inutilisable à l’usage (retour du propriétaire).
- **Retour et rétablissement** : deux boutons Undo et Redo, la maquette n’a qu’Undo.
- **Réduction de gain** : lue dans le graphe des coupures (valeur et barre), pas répétée dans le pied de page. La mesure est consommée par un seul lecteur.
- **Pied de page** : aide contextuelle seule, sans la mention de données simulées.
- **État du ducking** : texte sous Source et Target, à la place du badge de routage simulé.

## Choix techniques

- La courbe de transfert appelle le calcul DSP réel (`ui/GraphMaths.h` sur `engine/`).
- Audio vers interface : file SPSC bornée et atomiques (`plugin/Meters.h`). La FFT s’arrête quand la vue est cachée.
- Les libellés sont en anglais dans `ui/UiStrings.h`. Le nom `Strings.h` masquait `<strings.h>` sur un système de fichiers insensible à la casse.
- Les curseurs sont créés avant de rejoindre la fenêtre : `sendLookAndFeelChange()` reconstruit leurs champs avec le style du produit.

## Capture hors écran

    CONTORT_SNAPSHOT_DIR=build/snapshots build/macos-release/tests/plugin/contort-plugin-tests "[snapshot]"
