# Contort : reprise du développement

Rédigé le 27 décembre 2026 par Claude Code, à l’intention de Codex.

## Où reprendre

**La recette préliminaire en hôte est concluante** (Ableton Live, puis Reaper en CLAP, AU et VST3). R9 est profilée. Prochaine tâche : vérifier en hôte à 192 kHz (voir R9 plus bas), puis les points non essayés de la [recette](RECETTE.md). C09 est lancé. Les essais humains et la qualification multiplateforme restent à compléter.

## C09 — campagne en cours

Les six presets sont intégrés. Les nouveaux réglages utilisent une compensation de sortie fixe, ajustée sur les références synthétiques. Le lecteur autonome est généré dans `build/factory/Contort-AB.html`. Voir la [recette](RECETTE.md) pour le régénérer et la [matrice R1–R12](MATRICE.md) pour les résultats. CTest passe sur macOS et Linux ARM64, 9/9 sur chaque plateforme. Les validateurs macOS et la découverte VST3/CLAP Linux réussissent. Les essais formels R9, R10, R11 et R12 restent à compléter, ainsi que Windows et les validateurs Linux.

## Revue Codex après Claude

- C07. Le rappel d’une session depuis un callback hôte interrompt désormais l’ancienne restauration de l’Auto Gain et la suite d’une écriture Link. Pendant une écriture groupée ou un rappel de preset, la sauvegarde lit les paramètres précédant cette opération. La synchronisation reste hors du traitement audio. Un caractère nul suivi de données invalide le chargement.
- C08. Le statut Duck est un libellé accessible et la description de la courbe inclut Character. Tests ciblés sur les composants JUCE. VoiceOver et le parcours clavier complet restent à essayer.
- R9. Test de saturation de la file d’analyse pendant dix secondes audio, sans lecteur, suivi de la reprise. Mesure CPU à fréquence réelle et échéances absolues dans le simulateur. Le [rapport révisé](measurements/profil-r9.md) distingue ce banc du rendu de l’AU installé. Le test en station reste nécessaire.

Validation locale après revue sur M4, Release universel installé et signatures vérifiées. CTest 9/9, dont 28 cas plugin et 48 491 assertions. Auval et pluginval niveaux 5 et 10 réussis pour les formats concernés. Clap-validator compte 32 succès, 0 échec, 1 avertissement et 11 tests ignorés. Sur l’AU hors ligne, latence déclarée stable à 84 échantillons, trois dépassements sur 360 000 blocs à 192 kHz / 32 et aucun sur les cinq autres configurations.

## Git

Repartir de `main` sur [sybianca/contort](https://github.com/sybianca/contort). L’historique inclut C01–C06 (`f6b81af`) puis les travaux de `c07-host` jusqu’à C09. Confine reste indépendant.

## État des lots

| Lot | État |
|---|---|
| C01 | Local validé. Voir [GitHub Actions](https://github.com/sybianca/contort/actions) pour la CI. |
| C02, C03 | Faits, tests relancés. |
| C04 | Fait. **R9 ouverte.** |
| C05 | Fait. Écoute humaine R11 à faire. |
| C06 | Fait. Ducking confirmé dans Live par le propriétaire. |
| C07 | Fait et validé en local (tests, auval, pluginval, clap-validator). Latence et réouverture confirmées dans Live. Reste de R10 à couvrir. |
| C08 | Éditeur intégré, jugé fonctionnel en hôte. Clavier et lecteur d’écran à vérifier. |
| C09 | En cours. Six presets, lecteur A/B et mesures Auto Gain disponibles. Voir la [matrice R1–R12](MATRICE.md). |

## Constat à la reprise

Avant toute modification : compilation Release sans avertissement, 7/7 suites CTest, 49 cas et 129 914 assertions pour `contort-tests`. Les chiffres annoncés par Codex sont confirmés. Les 48 comparaisons de repliement n’ont pas été recomptées une à une, les tests de référence passent.

## Travail de la session

- Sous-modules JUCE et CLAP, plugin `plugin/`, éditeur `ui/`, tests `tests/plugin/`, `tests/check_spdx.cmake`.
- `engine/ParamTable.h` : table unique des 39 paramètres.
- `engine/` modifié : `Post::reset()` et `Band::reset()`, `Engine::reset()` sans allocation, prises d’analyse (`afterInput`, `band`, `tapInput`, `tapOutput`), Auto Gain ignore les cases d’historique au-delà du compteur, indices en `std::size_t` pour `-Wconversion`. Aucun changement voulu du rendu.
- `tools/Profile.cpp` (cible `contort-profile`) : mesures du profil R9. Non compilé sous Windows.
- `cmake/`, `CMakePresets.json`, `scripts/validate-macos.sh`, workflow CI réécrit, `THIRD_PARTY.md`, ADR, recette.

Décisions et écarts : [ADR 0001](adr/0001-integration-hote.md) (hôte), [ADR 0002](adr/0002-editeur-studio.md) (éditeur). Dépendances et révisions : [THIRD_PARTY](../THIRD_PARTY.md). IBM Plex Sans (TTF) copiée de Confine.

Identité : fabricant `Cnfp`, code `Cntr`, bundle et identifiant CLAP `org.confine.contort`. Les presets sont dans `~/Library/Audio/Presets/Confine Project/Contort`, extension `.contort`.

## Construire et vérifier

```sh
git submodule update --init --recursive
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
scripts/validate-macos.sh
```

La compilation installe et signe localement les trois formats.

## Résultats de la session Claude

macOS arm64 (Apple M4), Apple Clang 21, build universel Release, 27 décembre 2026, après la dernière modification du plugin. `contort-profile` a été ajouté ensuite : CTest 9/9 en build `dev`, bundles Release non reconstruits.

| Contrôle | Résultat |
|---|---|
| Compilation VST3, AUv2, CLAP | Réussie, aucun avertissement |
| Architectures et signature | x86_64 + arm64, signature ad hoc vérifiée |
| CTest | 9/9 |
| `contort-tests` (moteur) | 49 cas, 129 914 assertions |
| `contort-plugin-tests` | 22 cas, environ 48 370 assertions, plus la capture masquée |
| `auval -v aufx Cntr Cnfp` | SUCCEEDED |
| pluginval 5 et 10, VST3 et AU | 4/4 réussis |
| clap-validator 0.4.1 | 44 tests : 32 réussis, 0 échec, 1 avertissement, 11 ignorés |

Journaux des validateurs dans `build/validation/`. Aucune allocation ni verrou détecté dans `processBlock` et `reset` (opérateurs new/delete, plus interposition de malloc et des verrous sur macOS).

## Binaires

Dans `build/macos-release/plugin/Contort_artefacts/Release/` : `VST3/Contort.vst3`, `AU/Contort.component`, `CLAP/Contort.clap`. Copies installées dans `~/Library/Audio/Plug-Ins/{VST3,Components,CLAP}`. Signature ad hoc, pas de notarisation : distribution impossible en l’état.

## R9 : charge du moteur

Nouvelle campagne [engine-c07.csv](measurements/engine-c07.csv), même protocole `engine-full`, moteur de cette session, build natif arm64 hors hôte, charge moyenne de la machine entre 2 et 7. **R9 n’est pas satisfaite.**

| | Codex (`engine-final.csv`) | Session (`engine-c07.csv`) |
|---|---|---|
| p99 sous objectif | 36/36 | 36/36 |
| p99 maximal | 40,48 % | 40,18 % |
| 48 kHz / 128 / ×4, p99 et max | 10,28 % / 11,32 % | 10,23 % / 11,51 % |
| Dépassements muraux | 112 (7 configurations) | 26 (2 configurations) |
| dont pendant transition | 78 | 20 |
| Dépassements CPU du thread | 2 | **5** |
| Maximum CPU du thread | 110,34 % | 106,06 % |

`tools/check_cpu.py` échoue sur deux cas : départ ×2 à 192 kHz, blocs de 32 (maximum mural 100,15 %) et de 128 (580,36 %). La baisse des dépassements muraux ne prouve aucun gain : les conditions de machine diffèrent. La hausse des dépassements CPU n’est pas expliquée non plus.

**Profil révisé** dans [profil-r9](measurements/profil-r9.md). Les 43 % initialement annoncés étaient une médiane de maxima. Le test cadencé reproduit des retards à 192 kHz par blocs de 128 et 512. La cause reste à établir en hôte.

Ne pas relâcher les seuils. Conserver les campagnes existantes et nommer les nouvelles à part.

## Défauts et limites connus

- L’automation est échantillonnée au début du bloc.
- Latence : en réglage neutre le séparateur passe-tout étale l’impulsion, le pic tombe à 85 alors que l’arrivée est bien à 84. Le bypass restitue l’entrée à 84, bit pour bit.
- Fréquences hors 44,1–192 kHz : filtres décalés.
- Source Sidechain sans bus connecté : l’éditeur l’indique, sans repli sur le détecteur interne.
- clap-validator signale qu’un état aléatoire est « chargé » : JUCE ne permet pas de retourner un échec. L’état reste inchangé (test). Confine a le même avertissement.
- Chemin de presets Windows non compilé. Sur Linux, la recette des dossiers utilisateur reste à réaliser en hôte.
- `SnapshotTests.cpp` est masqué (`[.]`) et ne compare rien : il produit des images à regarder.

## Vérifications manuelles restantes

**Retour du propriétaire (hôte Ableton Live) :** essais préliminaires concluants après la correction des boutons. Interface fonctionnelle, effet audible, ducking et Auto Gain fonctionnent. Valeurs affichées limitées ensuite à 2 décimales. Le null-test à Global Mix 0 n’annulait pas : c’est attendu (séparateur passe-tout), la recette était fausse. Refait avec le Bypass de Contort : **silence**, la compensation de latence dans Live est confirmée (qualité non précisée). Format, fréquence et taille de bloc non rapportés.

**Saut de volume à la réactivation (rapporté en hôte, corrigé) :** la correction Auto Gain repartait à 0 dB, soit +12 dB mesurés à fort Drive. Elle est conservée désormais (test dédié). Le propriétaire a ensuite constaté le même saut à la réouverture du projet : la correction est maintenant enregistrée dans la session (`autoGainDb`). **Confirmé dans Live par le propriétaire : plus de saut.** Un projet enregistré avant ce changement ne la contient pas.

Avant cela, boutons presque impossibles à manipuler (glissement seulement horizontal), corrigé et couvert par `tests/plugin/KnobTests.cpp`, puis jugé bon en hôte.

**Reaper :** CLAP, AU et VST3 OK. **Charge CPU :** « acceptable à première vue », sans mesure ni conditions notées. Cela ne lève pas R9.

Pas rapportés ou pas essayés : double-clic, molette, ordre de tabulation, lecteur d’écran, dialogues de sauvegarde et de suppression de preset, écoute R11, Intel réel (le binaire x86_64 est construit, non exécuté). Voir [RECETTE](RECETTE.md).
