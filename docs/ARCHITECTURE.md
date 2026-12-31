# Contort — architecture de conception

Le contrat musical, LR4, les formats et l’isolation du moteur sont acquis. Studio, la cible fixe de 84 échantillons et la [licence AGPLv3](../LICENSE) sont retenus. Les algorithmes détaillés, autres budgets et identifiants ci-dessous constituent une proposition V1 à éprouver selon [SPEC](SPEC.md). Les [mesures du prototype](measurements/README.md) conduisent à retenir provisoirement 97 coefficients par étage, avec 36/12/0 échantillons de complément.

## Chemin stéréo

```text
entrée ┬─ délai D ────────────────────────────────────────────────┐
       └─ Input ┬─ détecteur interne ou aux → enveloppe → délai D │
                └─ LR4(f1)                                      │
                   ├ L1 → AP2 → Low  ─ cellule → gain Low ┐      │
                   └ H1 → LR4(f2) ┬ Mid  ─ cellule ───────┼ Σ    │
                                  └ High ─ cellule ───────┘ ↓    │
                                             gain Full → Output  │
                                                            └ bypass → sortie

cellule ┬ délai D → sec ────────────┬────────────┐
        └ ↑ → Drive → moteur → ↓ → DC → Tone → Auto Gain → Level
                                    Mix bande → Mix global → Solo
```

Le sec alimente les deux mélanges. Bypass de bande force leur résultat au sec. L’enveloppe retardée commande les deux gains selon Target. Le retard suit le trajet des échantillons, sans anticipation ni compensation de la dispersion fréquentielle du grave.

## Risques à lever en premier

1. **Somme colorée.** Par canal, L et H sont deux Butterworth identiques en cascade par branche, Q = 1/√2, même précompensation tan(πf/Fs), états double séparés. Aᵢ = Lᵢ + Hᵢ est passe-tout à réglage fixe. Construire AP2 par somme d’une seconde paire LR4 à f2 sur L1. Ainsi L1 A2 + H1 L2 + H1 H2 = A1 A2. Pour les coupures mobiles, traiter A1 puis A2 dans cet ordre comme témoin, avec les mêmes trajectoires et états initialement nuls. La distributivité reste utile, la platitude instantanée n’est plus garantie. Préférer des sections à variables d’état à intégration trapézoïdale pour la modulation.
2. **Annulation parallèle.** Le sec vient après compensation de phase. FIR symétriques sur l’humide, délai pur sur le sec pour préserver la somme à Mix nul. Quantifier l’écart d’amplitude près de Nyquist. Les filtres de timbre et de continu ont une phase propre, la non-linéarité ne possède pas de retard de groupe unique. Le bypass global prend l’entrée brute retardée, donc une annulation transitoire reste possible pendant son fondu avec la somme passe-tout. Évaluer ce creux sur basse tenue. Ne jamais déclarer A1 A2 comme latence fixe.
3. **Repliement contre CPU.** Essayer des demi-bandes FIR polyphasées par étages ×2, mêmes longueurs aller et retour, gain d’interpolation 2, décimation de phase zéro. Candidat initial écarté de 129/65/33 coefficients, indices j = 1…3. Retard théorique aller-retour Σ(Nj−1)/2^j = 64/80/84 échantillons hôte. Compléter de 20/4/0 pour D = 84 (1,75 ms à 48 kHz, calcul uniquement). Déclarer D y compris bypass, retarder aussi les commandes applicables à chaque étage selon le retard déjà parcouru. Une valeur constante coûte du temps en ×2 mais évite de renégocier la compensation en lecture. Le banc tools/filters.py compare aussi la cascade 193/97/49 et un IIR elliptique, notamment pour la dispersion, la part d’énergie avant le pic et les creux au mélange. Valider les filtres par R2–R4 et R9. Si un mode dépasse 84 échantillons, revoir les filtres. Documenter tout compromis avant de modifier la cible.
4. **États.** Préparer deux chemins humides par bande, conserver le séparateur et le sec communs. Amorcer la destination en parallèle pendant 10 ms au minimum et au moins D échantillons, fondre sur 20 ms, conserver seulement la dernière cible en attente. Garder DC et Tone après le fondu, maintenir les enveloppes de porte même hors Fuzz. Le coût transitoire des six chemins fait partie du budget. Aucun crossover en aval, même sur Low. La correction DC et les filtres de conversion ne servent jamais à contenir les harmoniques dans une bande.

## Frontières et temps réel

- CMake C++20. engine/ reçoit des vues de buffers stéréo et événements triés, sans JUCE. prepare réserve historiques, retards et banques pour ×8. Découper les grands blocs en tranches préparées, accepter zéro trame. FTZ/DAZ si disponibles, purger les états sous 1e−30, remplacer NaN/Inf par zéro et réinitialiser localement tout état contaminé. Calcul double, entrée de travail bornée à ±16 avant Input, aucun limiteur musical implicite.
- plugin/ adapte JUCE AudioProcessor, bus principal 2→2 et auxiliaire désactivé/mono/stéréo, paramètres, compensation et état. Lire l’aux avant toute écriture en place. Conserver les offsets fournis, sinon échantillonner au début du bloc et lisser. Instantanés complets dans trois buffers fixes avec échange atomique de propriété, dernier publié prioritaire. Sérialisation, historique et notifications de gestes hors audio. Aucun verrou, allocation, libération, exception, journal, disque, attente ou appel UI en traitement.
- ui/ vectoriel JUCE, chaînes anglaises centralisées. File SPSC de 32 paquets de 256 trames entrée/sortie stéréo, abandon du nouveau paquet si pleine, compteur de rupture pour redémarrer la FFT Hann 4096 hors audio. Dernier point moteur et réduction maximale par bloc via atomiques 32 bits vérifiées sans verrou. Rafraîchissement 30 Hz, pas de calcul FFT fenêtre fermée.
- tests/ Catch2 compare à des oracles indépendants. tools/ contort-render WAV flottant avec piste auxiliaire et contort-bench partagent engine. CI au push sur le moteur seul sous Linux ; chaque nuit macOS arm64 et x86_64, Windows et Linux x64, AUv2 sur Mac uniquement.

## Inventaire en lecture seule

Référence Confine 1b2580a, CLAUDE.md, docs/SPEC.md, docs/ui/mockup.html, docs/BACKLOG.md puis sources et THIRD_PARTY.md. Les fichiers source Confine portent AGPL-3.0-only. Aucun lien local ni import de code applicatif. Pour mutualiser le code, extraire ultérieurement un module versionné avec notices et tests, consommé par Contort à révision figée.

| Candidat | Dépendances et adaptation |
|---|---|
| engine/Ramp.h, Ducker.h | C++ standard. Tester la rampe en unités natives. Remplacer attaque fixe 10 ms, maintien de crête et gains effet/sec par le détecteur de SPEC. Écarter le réseau de réverbération. |
| plugin/CompareSlots, EditHistory, PresetStore, ParameterSet | JUCE, table et types Confine. Conserver B copié au premier accès et historique par case. Isoler les verrous de CompareSlots, remplacer XML, chemins et paramètres. |
| ui/Theme, Fonts, Knob, ValueEntry, PresetBar, CompareBar, DuckMeter | JUCE GUI, Context, Strings, gestes et table du produit. Injecter ces dépendances, extraire d’abord palette et dessin. Remplacer ResponseWorker et la courbe temporelle par analyse et transfert. |

Versions candidates relevées dans l’inventaire local, à contrôler au gel des dépendances. JUCE 9.0.7 sous AGPLv3, SDK VST3 3.8.0 MIT, clap-juce-extensions cacbc07d avec clap 1.2.10 et clap-helpers a380c978 MIT, Catch2 3.16.1 BSL-1.0 pour tests. IBM Plex Sans 2.0.0 pour le futur binaire, Fontsource 5.3.1 WOFF2 pour ces maquettes, OFL-1.1 IBM, notice intégrée. Pas de Preact. Contort reprend la convention SPDX AGPL-3.0-only de Confine pour son propre code.

## Réalisation C07 et C08

Le plugin vit dans `plugin/` et `ui/`, `engine/` reste sans JUCE. La table des 39 paramètres est dans [ParamTable.h](../engine/ParamTable.h). Les écarts avec les frontières décrites plus haut (pas de triple tampon d’instantanés, automation au début du bloc, état JSON) sont motivés dans [ADR 0001](adr/0001-integration-hote.md) et [ADR 0002](adr/0002-editeur-studio.md).

## Réalisation C04 à C06

Le point d’entrée actuel est [Engine.h](../engine/Engine.h). Préparer par instance avec la fréquence et un instantané Settings, appliquer les changements avec set, puis traiter chaque trame stéréo avec process. L’entrée facultative pointe vers une seule trame auxiliaire, consommée immédiatement. Un pointeur nul matérialise la déconnexion. L’adaptateur d’hôte duplique un sidechain mono et publie les indicateurs par atomiques.

- Le chemin retenu à ce stade emploie trois étages de 97 coefficients au maximum. Chaque conversion conserve deux phases synchrones entre canaux. Le retard des commandes Drive et Character jusqu’au noyau vaut 24, 36 ou 42 trames hôte selon le facteur. Les commandes de sortie et l’enveloppe sont retardées de 84. La mesure de phase R1 isole les filtres LR4.
- Les sections de séparation sont des biquads transposés. Les deux tangentes précalculées à chaque pas de rampe servent aux sections des deux canaux. L’oracle mobile réévalue indépendamment la récurrence avec les coefficients des deux trames précédentes. Les tests de mouvement restent nécessaires en hôte.
- Chaque bande possède deux Voice préparables sans allocation. La nouvelle voix hérite du niveau d’enveloppe, se remplit pendant 10 ms et rejoint la sortie par fondu de 20 ms. La dernière demande remplace les demandes en attente. Un unique Post maintient les états DC, Tone et mesure de niveau pendant tout le fondu.
- Le retrait du continu utilise un passe-haut bilinéaire à 3 Hz normalisé à Nyquist. Tone emploie un plateau haut RBJ. Deux historiques circulaires d’énergie pondérée K par bande occupent ensemble 6,9 Mo à 48 kHz pour les trois bandes et 27,6 Mo à 192 kHz. Ils sont réservés dans prepare. Après 3 s de remplissage, la correction évolue de 2 dB/s au plus. À l’activation, le gain linéaire rejoint la correction en 10 ms.
- Le détecteur utilise le maximum stéréo après Input ou celui de l’auxiliaire. La disparition du bus engage Release sans commutation. L’état du bus est instantané. Le compteur reductionDb suit la commande appliquée à Low et revient à zéro au bypass global. L’éditeur affiche la réduction et l’état du sidechain.
- La première version ne demande aucun droit de planification temps réel. Le chronométrage hors hôte inclut les interruptions du système. La colonne CPU du banc dynamique sert à identifier les dépassements imputables au travail du thread. La validation de la contrainte de temps réel reste conditionnée à R9.
