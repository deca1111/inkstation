# Jalon 4a : sommeil profond, démo sans capteur — plan

> **Exécution :** en direct avec Léo (`superpowers:executing-plans`).
> Le jalon 4 est avancé en deux temps : **4a** maintenant (le cycle de sommeil, sans capteur, sans
> mesure de consommation) et **4b** plus tard (avec le capteur, rafraîchissement seulement si nécessaire,
> mesure au multimètre). Raison : Léo n'a ni le capteur ni de fils supplémentaires sous la main ;
> l'écran est déjà branché (jalon 1).

**But :** l'ESP se réveille seul toutes les 60 s. Il affiche le numéro du cycle, la cause du réveil,
la température **de la puce** et le temps de vie approximatif, puis se rendort en sommeil profond.

**Architecture :** tout se passe dans `setup()`, qui s'exécute à chaque réveil, comme un démarrage.
`loop()` n'est jamais atteint. Un compteur en mémoire RTC (`RTC_DATA_ATTR`) survit au sommeil profond.
Fin de cycle : `display.hibernate()`, `esp_sleep_enable_timer_wakeup()`, `esp_deep_sleep_start()`.

**Spec :** `docs/superpowers/specs/2026-12-05-thermometre-epaper-design.md` (section « Architecture du programme »).

## Contraintes globales

- Intervalle de sommeil : `SLEEP_SECONDS = 60` (valeur de démo ; l'intervalle réel sera choisi au jalon 4b).
- Température : `temperatureRead()`, le capteur interne du C3. Elle mesure la puce, pas la pièce,
  et lit trop haut : on l'affiche comme « puce ».
- Les polices GFX ne couvrent que l'ASCII : pas d'accents, pas de `°`. Le symbole degré est dessiné
  à la main (un petit cercle) ; les textes affichés à l'écran sont sans accents.
- Câblage et classe d'écran : inchangés depuis le jalon 1.

## Points d'attention

1. **Téléversement impossible** : l'USB disparaît pendant le sommeil. Passer par BOOT + RST, ou
   téléverser pendant le rafraîchissement, quand la puce est éveillée.
2. **Moniteur série vide après un réveil** : l'USB se ré-énumère à chaque réveil. L'écran est la sortie
   de référence ; le moniteur n'est qu'un bonus.
3. **Compteur remis à 1** : c'est attendu après une coupure d'alimentation ou un appui sur RST
   (réinitialisation complète, la mémoire RTC est effacée). Seul le sommeil profond conserve la mémoire RTC.

---

### Tâche 1 : code de la démo

**Fichiers :** remplacer `src/main.cpp`.

- [x] `RTC_DATA_ATTR uint32_t wakeCount`, incrémenté à chaque passage dans `setup()`.
- [x] Cause du réveil via `esp_sleep_get_wakeup_cause()` : `ESP_SLEEP_WAKEUP_TIMER` → « minuterie »,
      sinon « demarrage ».
- [x] Écran : grand « Cycle N » en noir, température de la puce en rouge avec degré dessiné,
      la cause et le temps de vie approximatif en petit.
- [x] `pio run` réussit.

### Tâche 2 : observation (Léo)

- [x] **Prédictions** : toutes les combien de secondes l'écran change-t-il vraiment ? Que devient le
      compteur après un appui sur RST ?
- [ ] Téléverser et observer au moins trois cycles ; chronométrer l'intervalle réel.
      *(2026-12-05 : un cycle vu ; les cycles suivants échouent à cause des faux contacts
      sur les broches non soudées — BUSY mal lu, rafraîchissement « instantané ». À refaire
      après soudure. Instrumentation ajoutée : LED pendant l'éveil, journal horodaté,
      attente du moniteur après un démarrage.)*
- [x] Appuyer sur RST et vérifier la prédiction sur le compteur.
- [x] Commit et push (version instrumentée, en attendant la soudure).
