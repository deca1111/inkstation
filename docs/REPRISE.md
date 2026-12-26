# Reprise du projet (26 décembre 2026)

Note pour Léo et son agent. Elle résume une session faite sur un autre PC : du
scan I²C (jalon 2) à une station complète sur breadboard, version **v8**.

## 1. Récupérer le travail

Tout est dans `inkstation-v8.mbox` : une série de commits, à appliquer sur
`main` (commit `275c3e4`). Commiter ou remiser d'abord tout changement local.

```
git fetch origin
git switch -c weather-station-breadboard origin/main
git am inkstation-v8.mbox
```

- En cas de conflit : `git am --abort`, puis appliquer sur `275c3e4` et fusionner.
- Ne pas commiter le `.mbox`. Demander à Léo avant de pousser ou de fusionner.
- Copier `include/secrets.example.h` en `include/secrets.h` et laisser Léo y
  mettre son Wi-Fi (2,4 GHz). Ce fichier est ignoré par Git : **ne jamais le commiter**.
- Compiler : `pio run -e esp32c3`, puis `pio run -e ota`.

## 2. Où en est la station

La carte a la **v7** (la v8 n'a pas été confirmée dessus). L'écran affiche la version en bas à gauche.

| Fonction | État |
|---|---|
| Capteur AHT20 + BMP280 | validé |
| Écran, affichage retourné (`SCREEN_ROTATION = 3`) | validé, rafraîchissement ~19 s |
| Bouton, veille sur USB | validé |
| Alimentation sur batterie, tension affichée | validé (non comparée à un multimètre) |
| Envoi par USB sans BOOT + RST | validé depuis la v7 |
| Mise à jour par Wi-Fi | **jamais réussie jusqu'au bout** |
| Symbole de charge | **pas fiable** |
| Arrêt sous 3,3 V, « Batterie vide » | jamais testé |
| Consommation, autonomie | jamais mesurées |

## 3. Câblage testé

| ESP32-C3 | Vers |
|---|---|
| 3.3 | VCC de l'écran, VDD du capteur |
| G | toutes les masses |
| 5V | OUT+ du TP4056 (via l'interrupteur) |
| 0 | milieu du pont 1 MΩ / 1 MΩ (OUT+ → G), 100 nF entre 0 et G |
| 1 / 3 / 4 / 6 / 7 / 10 | écran : D/C / RES / SCL / SDA / CS / BUSY |
| 20 / 21 | capteur : SDA / SCL |
| 5 | bouton, vers G (pull-up interne) |

**Ne jamais brancher l'USB de l'ESP avec la batterie connectée** : le 5 V peut
remonter vers la cellule sans passer par le chargeur. Charger par l'USB-C du TP4056.

## 4. Fonctionnement

- Cycle : mesure, écran si besoin, repos de 5 min ou jusqu'au bouton. Sommeil
  profond sur batterie ; sur USB, la puce reste éveillée pour garder le port série.
- Redessin : 0,3 °C, 2 %, 1 hPa, un changement d'alimentation, un appui, ou une fois par heure.
- **Mise à jour Wi-Fi** : tenir le bouton 3 s ou plus, jusqu'au clignotement rapide.
  Clignotement lent = prêt pendant 5 min, lancer alors `pio run -e ota -t upload`.
  Un nouvel appui quitte ce mode. 3 longs clignotements = Wi-Fi raté.
- `scripts/ota_password.py` donne à l'envoi le mot de passe lu dans `secrets.h`.

## 5. Pièges rencontrés

- **Rails de la breadboard coupés au milieu** : cause de deux pannes (capteur muet, bouton sans effet).
- **Antenne de la Super Mini** : l'ESP capte bien la box (-61 dBm), mais elle l'entend mal.
  Sur la breadboard, la connexion échoue même à 19,5 dBm. Carte sortie, réponses de la
  box : 50 % à 8,5 dBm, 70 % à 11, 100 % à partir de 13. D'où 15 et 19,5 dBm dans la v8.
  Plus loin de la box, l'envoi a encore échoué. Refaire l'essai tout près, hors breadboard.
- **`No response from device` (Windows)** : le pare-feu bloquait le `python.exe` de
  PlatformIO. Il faut l'autoriser en TCP entrant, sur le réseau local.
- **Port série absent sur batterie** : normal en sommeil profond.
  Secours : tenir BOOT, appuyer sur RST, relâcher BOOT ; RST après l'envoi.
- **Avertissement `display() was hidden`** à la compilation : sans conséquence.

## 6. Suite possible

1. Envoyer la v8 en USB, puis réessayer une mise à jour Wi-Fi près de la box.
2. **Charge** : la v8 la déduit d'un saut de tension (3,86 → 4,23 → 3,87 V mesurés),
   mais elle l'a manquée à 4,14 V, chargeur branché. Plus sûr : lire IN+ du TP4056 par un
   pont de deux résistances égales vers GPIO1 (jamais en direct : 5 V), en déplaçant D/C
   de l'écran sur GPIO2. À valider : GPIO2 est une broche de démarrage.
3. **PCB sur mesure** (idée de Léo) : aucun cuivre sous l'antenne ni autour, sur aucune
   couche ; antenne au bord ou qui dépasse, loin de la batterie et de l'écran.
4. **Domotique** (mise de côté, pas de Home Assistant pour l'instant) : Bluetooth BTHome
   conseillé, plus économe et sans connexion à établir ; sinon MQTT en Wi-Fi.
5. README, spec et plan du jalon 2 ne sont pas à jour (jalons 2 à 5 bien avancés).

`hardware/weather-station/` est la copie telle quelle de l'exemple de dryfit. Dans la
variante « Compact cube », l'antenne pointe vers le milieu de la plaque : à revoir.
Vérifier aussi l'ordre des deux rangées de broches de l'ESP sur la vraie carte avant de
souder : il diffère entre deux versions de la bibliothèque dryfit.

## 7. Les versions

Un commit par étape, pour comparer ou revenir en arrière :

| Étape | Apport |
|---|---|
| capteur | lecture AHT20 + BMP280 dans le moniteur |
| bouton | réveil du sommeil profond par GPIO5 |
| station | capteur + écran + bouton + sommeil |
| v1 | batterie et mise à jour Wi-Fi |
| v2 | détection de charge |
| v3 | envoi plus tolérant, mots de passe avec espaces |
| v4 | test des puissances d'émission (diagnostic) |
| v5 | pas de sommeil profond sur USB |
| v6 | recherche du réseau et raison des échecs (diagnostic) |
| v7 | USB détecté aussi par la tension |
| v8 | émission à 15 / 19,5 dBm, test des puissances retiré |
