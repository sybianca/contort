# R9 : profil du moteur

27 décembre 2026, Apple M4, build natif arm64 Release, charge moyenne de la machine entre 1 et 3. Outil [Profile.cpp](../../tools/Profile.cpp). Aucun code du moteur modifié, aucun seuil changé. **R9 reste ouverte.**

```sh
cmake --build build/dev --target contort-profile
build/dev/contort-profile
taskpolicy -b build/dev/contort-profile
build/dev/contort-profile realtime
```

Sorties brutes : [étages](profil-r9-etages.txt), [cœurs économes](profil-r9-coeurs-economes.txt), [temps réel](profil-r9-temps-reel.txt).

## Coût de calcul, thread au premier plan

Régime établi à 48 kHz, ns par trame stéréo. 100 % d’un cœur vaut 20 833 ns.

| Qualité | Saturation | Overdrive | Distortion | Fuzz |
|---|---|---|---|---|
| ×2 | 328 | 379 | 428 | 347 |
| ×4 | 482 | 607 | 727 | 557 |
| ×8 | 824 | 1044 | 1302 | 1003 |

Répartition en ×4, Saturation (482 ns) :

| Poste | ns | Part |
|---|---|---|
| 3 voix suréchantillonnées (88 chacune) | 264 | 55 % |
| 3 Post, DC, Tone, Auto Gain (34 chacun) | 102 | 21 % |
| Séparateur | 18 | 4 % |
| Reste, par différence : mélange, gains, retards, ducking | ~98 | 20 % |

Auto Gain actif ou non ne change rien : la mesure tourne toujours.

Les transitions font tourner deux voix par bande. Pire cas mesuré (tout change à la fois, 192 kHz, 32 échantillons) : 22 % établi, 32 % en moyenne, **43 % au pire bloc**. Thread au premier plan, le calcul seul n’explique donc aucun dépassement.

## Ce qui domine : la vitesse du cœur

- Sous `taskpolicy -b` (tâche de fond, cœurs économes et fréquence réduite), le même moteur coûte **4,6 à 5,9 fois plus**. Les transitions à 192 kHz atteignent 318 %. C’est une borne défavorable, pas la situation d’un hôte.
- Thread temps réel cadencé (politique time-constraint, sans audio workgroup), 30 s par cas, deux exécutions : aucun dépassement à 48 kHz, ni à 192 kHz / 32. **Dépassements à 192 kHz / 128 (18 189 puis 27 772 blocs sur 45 000) et 192 kHz / 512 (1 746 puis 2 882 sur 11 250).** La médiane y est 4 à 12 fois le coût établi mesuré au premier plan.

L’écart entre 32 et 128 échantillons n’est pas expliqué. L’hypothèse est que macOS choisit un cœur ou une fréquence bas pour ce thread peu chargé ; le cœur utilisé n’a pas été relevé. Cette émulation ne reproduit pas un hôte, qui rattache ses threads à un audio workgroup. **À vérifier dans Live et Reaper à 192 kHz / 128 et 512**, en changeant l’Oversampling pendant la lecture.

## Gains possibles dans le moteur

| Piste | Gain estimé | Effet sur le son |
|---|---|---|
| Demi-bandes en SIMD sur les deux canaux | Filtre 31 % plus rapide (14,4 → 9,9 ns), soit environ 8 % du moteur en ×4, 12 % en ×8 | Aucun : sorties identiques bit pour bit sur l’essai |
| Courbe Distortion (deux `pow` par échantillon, 14 ns contre 3 à 7 pour les autres) | Jusqu’à la moitié du coût en ×8 Distortion | Change le calcul : R4 à revalider |
| Gains constants recalculés à chaque échantillon (`pow`, `log10`) | Non mesuré isolément, compris dans le « reste » | Aucun si mis en cache à l’identique |

Écartés par la mesure : `Voice::prepare` coûte 0,2 à 0,4 µs par appel, et la reconstruction de la courbe pendant une rampe de Drive environ 4 ns par trame. Décaler les bandes pendant une transition ne vise qu’un pic à 43 %.

Aucune de ces pistes ne rattrape un facteur 5. Elles ne suffiront donc pas, seules, à fermer R9 dans les conditions défavorables ci-dessus. Ordre proposé : d’abord la mesure en hôte, puis la piste SIMD si la marge manque.
