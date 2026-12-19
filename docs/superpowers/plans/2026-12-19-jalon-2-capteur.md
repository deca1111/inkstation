# Jalon 2 : le capteur dans le moniteur série — plan

> **Exécution :** en direct avec Léo (`superpowers:executing-plans`). Léo câble, prédit,
> téléverse et observe ; Claude explique, écrit le code et relit.
> La démo de sommeil profond est conservée dans l'étiquette Git `jalon-4a`.

**But :** brancher le module AHT20 + BMP280, trouver ses adresses sur le bus I²C, puis afficher
température, humidité et pression dans le moniteur série.

**Architecture :** deux étapes, chacune avec son propre `src/main.cpp`.
1. **Scan I²C** sans bibliothèque : on interroge les 126 adresses possibles et on affiche celles
   qui répondent. Le scan tourne en boucle, toutes les 3 s, pour repérer les faux contacts.
2. **Lecture** avec les bibliothèques Adafruit (`Adafruit AHTX0`, `Adafruit BMP280 Library`),
   une mesure toutes les 2 s. L'écran n'est pas utilisé dans ce jalon.

**Spec :** `docs/superpowers/specs/2026-12-05-thermometre-epaper-design.md` (jalon 2).

## Contraintes globales

- Bus I²C sur **SDA = GPIO20**, **SCL = GPIO21** (brochage figé dans la spec).
- Le module est alimenté en **3,3 V**, jamais en 5 V.
- L'écran peut rester branché : il est sur d'autres broches (SPI).
- Adresses attendues : AHT20 = `0x38` ; BMP280 = `0x77` ou `0x76` selon le module.

## Câblage

| Module (sérigraphie) | ESP32-C3 Super Mini |
|---|---|
| VIN (ou VCC) | 3.3 |
| GND | G |
| SDA | 20 |
| SCL | 21 |

On câble **USB débranché**, puis on revérifie VIN et GND avant de brancher.

## Points d'attention

1. **Rien trouvé au scan** : SDA et SCL inversés, alimentation absente, ou faux contact.
   Une inversion ne casse rien : le bus ne répond simplement pas.
2. **Adresses qui apparaissent et disparaissent** : faux contact. C'est le scan en boucle qui le révèle.
3. **Broches non soudées** : sur une breadboard, des broches simplement posées donnent les mêmes
   faux contacts qu'au jalon 1. Les souder avant de conclure à un problème de code.
4. **Résistances de tirage** : SDA et SCL sont des lignes à drain ouvert, qu'une résistance tire
   à l'état haut au repos. Le module en a déjà sur sa carte : rien à ajouter.

---

### Tâche 1 : scan I²C

**Fichiers :** remplacer `src/main.cpp` (aucune bibliothèque à ajouter : `Wire` fait partie du framework).

- [x] Scan des adresses 1 à 126 avec `Wire.beginTransmission()` / `endTransmission()`
      (0 = un périphérique a répondu), affichage en hexadécimal, recommencé toutes les 3 s.
- [x] `pio run` réussit.

### Tâche 2 : câblage et scan (Léo)

- [ ] **Prédictions** : combien d'adresses le scan va-t-il trouver, et lesquelles ?
      Que se passerait-il avec SDA et SCL inversés ?
- [ ] Câbler selon le tableau, USB débranché, puis vérifier l'alimentation.
- [ ] Téléverser et ouvrir le moniteur : noter les adresses trouvées.
- [ ] Bouger doucement les fils pendant le scan : la liste reste-t-elle stable ?

### Tâche 3 : lecture des mesures

**Fichiers :** `platformio.ini` (ajouter les deux bibliothèques Adafruit), remplacer `src/main.cpp`.

- [ ] Initialiser l'AHT20 et le BMP280 avec l'adresse trouvée à la tâche 2 ; message clair si l'un
      des deux ne répond pas.
- [ ] Toutes les 2 s : température et humidité (AHT20), température et pression (BMP280),
      plus la température de la puce, pour comparer.
- [ ] `pio run` réussit, puis figer les versions des bibliothèques dans `lib_deps`.

### Tâche 4 : observation (Léo)

- [ ] **Prédictions** : les trois températures seront-elles identiques ? Laquelle sera la plus haute ?
      Que fera l'humidité si tu souffles sur le capteur ?
- [ ] Souffler sur le capteur : l'humidité grimpe, puis redescend en quelques secondes.
- [ ] Comparer la pression affichée à celle de la météo locale.
- [ ] Commit, push, étiquette `jalon-2`, README à jour.
