# Contort : reprise du développement

Rédigé le 27 décembre 2026 par Claude Code, à l’intention de Codex.

## Où reprendre

**La recette préliminaire en hôte est concluante** (Ableton Live, puis Reaper en CLAP, AU et VST3). R9 est profilée. Prochaine tâche : vérifier en hôte à 192 kHz (voir R9 plus bas), puis les points non essayés de la [recette](RECETTE.md). La CI distante demande l’accord du propriétaire pour publier le dépôt. C09 peut être préparé quand le propriétaire le décide.

## Git

Le dossier n’était pas un dépôt. `git init` a été fait. `main` contient le travail de Codex tel que reçu (`f6b81af`). Le travail de cette session est sur la branche `c07-host`, **non fusionnée dans `main`** : repartir de `c07-host`. Aucun dépôt distant, rien n’a été publié. Confine n’a pas été modifié.

## État des lots

| Lot | État |
|---|---|
| C01 | Local validé. CI distante jamais exécutée. |
| C02, C03 | Faits, tests relancés. |
| C04 | Fait. **R9 ouverte.** |
| C05 | Fait. Écoute humaine R11 à faire. |
| C06 | Fait. Ducking confirmé dans Live par le propriétaire. |
| C07 | Fait et validé en local (tests, auval, pluginval, clap-validator). Latence et réouverture confirmées dans Live. Reste de R10 à couvrir. |
| C08 | Éditeur intégré, jugé fonctionnel en hôte. Clavier et lecteur d’écran à vérifier. |
| C09 | Non commencé. |

## Constat à la reprise

Avant toute modification : compilation Release sans avertissement, 7/7 suites CTest, 49 cas et 129 914 assertions pour `contort-tests`. Les chiffres annoncés par Codex sont confirmés. Les 48 comparaisons de repliement n’ont pas été recomptées une à une, les tests de référence passent.

## Travail de la session

- Sous-modules JUCE et CLAP, plugin `plugin/`, éditeur `ui/`, tests `tests/plugin/`, `tests/check_spdx.cmake`.
- `engine/ParamTable.h` : table unique des 39 paramètres.
- `engine/` modifié : `Post::reset()` et `Band::reset()`, `Engine::reset()` sans allocation, prises d’analyse (`afterInput`, `band`, `tapInput`, `tapOutput`), Auto Gain ignore les cases d’historique au-delà du compteur, indices en `std::size_t` pour `-Wconversion`. Aucun changement voulu du rendu.
- `tools/Profile.cpp` (cible `contort-profile`) : mesures du profil R9. Non compilé sous Windows ni Linux.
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

## Résultats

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

**Profil réalisé** : [profil-r9](measurements/profil-r9.md). Au premier plan le pire bloc est à 43 %. La vitesse du cœur choisi par macOS pèse bien plus que le code (facteur 5). Une émulation temps réel dépasse à 192 kHz / 128 et 512 : à vérifier en hôte avant d’optimiser. Le SIMD des demi-bandes ne donnerait qu’environ 8 à 12 %.

Ne pas relâcher les seuils. Conserver les campagnes existantes et nommer les nouvelles à part.

## Défauts et limites connus

- L’automation est échantillonnée au début du bloc.
- Latence : en réglage neutre le séparateur passe-tout étale l’impulsion, le pic tombe à 85 alors que l’arrivée est bien à 84. Le bypass restitue l’entrée à 84, bit pour bit.
- Fréquences hors 44,1–192 kHz : filtres décalés.
- Source Sidechain sans bus connecté : l’éditeur l’indique, sans repli sur le détecteur interne.
- clap-validator signale qu’un état aléatoire est « chargé » : JUCE ne permet pas de retourner un échec. L’état reste inchangé (test). Confine a le même avertissement.
- Chemins de presets Windows et Linux jamais compilés.
- `SnapshotTests.cpp` est masqué (`[.]`) et ne compare rien : il produit des images à regarder.

## Vérifications manuelles restantes

**Retour du propriétaire (hôte Ableton Live) :** essais préliminaires concluants après la correction des boutons. Interface fonctionnelle, effet audible, ducking et Auto Gain fonctionnent. Valeurs affichées limitées ensuite à 2 décimales. Le null-test à Global Mix 0 n’annulait pas : c’est attendu (séparateur passe-tout), la recette était fausse. Refait avec le Bypass de Contort : **silence**, la compensation de latence dans Live est confirmée (qualité non précisée). Format, fréquence et taille de bloc non rapportés.

**Saut de volume à la réactivation (rapporté en hôte, corrigé) :** la correction Auto Gain repartait à 0 dB, soit +12 dB mesurés à fort Drive. Elle est conservée désormais (test dédié). Le propriétaire a ensuite constaté le même saut à la réouverture du projet : la correction est maintenant enregistrée dans la session (`autoGainDb`). **Confirmé dans Live par le propriétaire : plus de saut.** Un projet enregistré avant ce changement ne la contient pas.

Avant cela, boutons presque impossibles à manipuler (glissement seulement horizontal), corrigé et couvert par `tests/plugin/KnobTests.cpp`, puis jugé bon en hôte.

**Reaper :** CLAP, AU et VST3 OK. **Charge CPU :** « acceptable à première vue », sans mesure ni conditions notées. Cela ne lève pas R9.

Pas rapportés ou pas essayés : double-clic, molette, ordre de tabulation, lecteur d’écran, dialogues de sauvegarde et de suppression de preset, écoute R11, Intel réel (le binaire x86_64 est construit, non exécuté). Voir [RECETTE](RECETTE.md).
