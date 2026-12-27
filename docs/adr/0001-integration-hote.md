# ADR 0001 : intégration hôte (C07)

Statut : appliqué le 27 décembre 2026. Précise ou modifie la conception d’ARCHITECTURE.md.

## Décisions

1. **Table unique** `engine/ParamTable.h`, sans JUCE : 39 identifiants, plages, lois, choix et conversion vers `Settings`. Version d’ID 1.
2. **Noms d’hôte** préfixés par bande (« Low Drive ») : les hôtes et auval exigent des noms distinguables. Les libellés de l’interface restent ceux de SPEC.
3. **Pas de triple tampon d’instantanés**. `processBlock` lit les 39 atomiques de l’APVTS au début du bloc, comme Confine. Un rappel de preset lu à moitié est corrigé au bloc suivant et toutes les valeurs sont lissées. Le triple tampon prévu aurait dupliqué l’APVTS et entré en concurrence avec l’automation.
4. **Automation** échantillonnée au début du bloc (JUCE ne transmet pas les offsets).
5. **Reset sans allocation** : `Engine::reset()` ajouté. L’historique Auto Gain n’est plus effacé à la remise à zéro, les cases au-delà du compteur sont ignorées.
   La correction Auto Gain en dB est conservée par `reset` et `prepareToPlay` : la remettre à zéro faisait revenir le plugin jusqu’à 12 dB trop fort quand l’hôte le réactivait (constaté dans Live). Elle est aussi enregistrée dans la session (`autoGainDb`, propriété facultative, schéma 1 inchangé), hors presets. Une session sans cette propriété repart de 0 dB.
6. **Bus principal stéréo 2→2 uniquement** (SPEC). Aucun mono principal, contrairement à Confine.
7. **Bypass hôte** : paramètre `bypass` déclaré comme bypass de l’hôte. `processBlockBypassed` passe par le moteur avec bypass forcé, la latence reste 84.
8. **Queue** déclarée de 1 s (passe-haut 3 Hz sous −120 dB).
9. **État** en JSON (SPEC), et non XML comme Confine. Un état étranger, futur ou abîmé est refusé sans mutation.
10. **Fréquences hors 44,1–192 kHz** : le moteur calcule avec la borne la plus proche, les fréquences de filtres sont alors décalées.
