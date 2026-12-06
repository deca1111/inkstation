# Thermomètre e-paper sur batterie : design

*Date : 2026-12-05. Statut : validé par Léo. Projet : `inkstation`.*

## Intention

Léo veut un petit afficheur autonome de température et d'humidité, sur batterie,
dans un boîtier simple imprimé en 3D. C'est son **premier projet électronique** :
le but est autant de **comprendre** ce qu'on fait que d'avoir l'objet. Le projet
vit dans un dépôt GitHub propre, et pourra plus tard servir de base à de la
domotique (Home Assistant, etc.).

## Objectifs, non-objectifs, anti-objectifs

**Objectifs (v1)**
- Afficher température, humidité (et pression, déjà disponible sur le capteur) sur l'écran e-paper.
- Tenir **plusieurs mois** sur une batterie LiPo rechargeable en USB-C.
- Un boîtier imprimé en 3D qui tient tout l'ensemble.
- Léo sait expliquer chaque partie : câblage, bus I²C et SPI, sommeil profond, alimentation.

**Non-objectifs (v1)**
- Pas de WiFi, pas de Home Assistant, pas d'envoi de données (ce sera une étape ultérieure).
- Pas de circuit imprimé sur mesure : fils et modules du commerce.

**Anti-objectifs (échec même si ça marche)**
- Claude a tout fait et Léo ne sait pas pourquoi ça marche.
- Un appareil qu'il faut recharger chaque semaine.

## Contraintes de méthode (pédagogie)

*Demandé par Léo :* avancer étape par étape, avec à chaque jalon **un résultat
« cool » visible** qui montre qu'on progresse et fait découvrir une nouvelle chose
(par exemple un « Hello World » sur l'écran).

*Proposition de Claude, à corriger par Léo :*
- Chaque jalon court se termine par un **test que Léo fait lui-même**
  (il branche, il téléverse, il observe) et une **question de compréhension**.
- Avant de lancer un programme, Léo **prédit** ce qui va se passer.
- Claude explique avant d'écrire du code, garde chaque étape petite, et laisse
  Léo modifier des parties du code (changer une broche, un délai, un texte d'affichage).
- Léo fait toutes les manipulations physiques (câblage, soudure, mesures).
- **Le boîtier est la partie de Léo, en quasi-autonomie.** Il maîtrise Fusion 360 et a une
  imprimante 3D. Claude fournit les cotes et contraintes (ventilation du capteur,
  accès à l'USB-C, place de la batterie) et donne son avis si Léo le demande.

## Outillage

- Léo n'a pas encore de fer à souder, de breadboard, de fils dupont ni de multimètre :
  il les utilisera **chez un ami**.
- En attendant, on bricole : l'écran est livré avec sa nappe de câbles, et les broches
  de l'ESP sont simplement posées dans les trous, sans soudure. Ce n'est pas stable, mais ça
  suffit pour les premiers tests. En cas de comportement bizarre, **suspecter d'abord un
  mauvais contact**.
- Le soudage des broches et les mesures au multimètre (consommation, LED, diode)
  se font lors d'une session chez l'ami, avant les jalons 4 et 5.
- **Mise à jour du 2026-12-06** : Léo a commandé sur AliExpress son propre matériel de
  prototypage (breadboard MB102 830 points avec module d'alimentation et fils, puis d'autres
  articles : instruments de mesure, composants). Toujours pas de fer à souder : la soudure
  reste chez l'ami. Le projet reprend à la réception des colis. Léo a aussi une deuxième
  ESP32-C3 Super Mini en réserve.
- Pour mesurer le courant de sommeil (jalon 4b), le multimètre doit avoir un **calibre µA**.

## Matériel

| Pièce | Ce qu'on sait | Source |
|---|---|---|
| ESP32-C3 Super Mini | 16 broches, USB natif (détecté comme `VID_303A PID_1001`, COM3), LED bleue sur GPIO8, boutons BOOT (GPIO9) et RST, LED rouge d'alimentation, **pas de chargeur batterie** | fiche AliExpress, détection Windows |
| Écran WeAct 2,9" noir/blanc/rouge, 296×128 | SPI (BUSY, RST, DC, CS, SCK, SDA/MOSI, VCC, GND), rafraîchissement complet ~15 s, pas de rafraîchissement partiel en mode rouge | Léo, fiche AliExpress, avis |
| Capteur AHT20 + BMP280 | une carte, deux capteurs sur le même bus I²C : AHT20 = température + humidité, BMP280 = pression + température | Léo (« je crois », à confirmer au scan I²C) |
| TP4056 USB-C avec protection | charge LiPo 3,7 V, protection surcharge, décharge profonde, court-circuit | fiche AliExpress |
| Batterie LiPo 3,7 V | **inconnue** : Léo ne sait pas s'il en a une. Taille choisie selon le boîtier. | — |

## Approches envisagées

| | Outil | Pour | Contre |
|---|---|---|---|
| **A (retenue)** | PlatformIO dans VS Code, framework Arduino, C++ | dépôt reproductible (`platformio.ini` déclare carte et bibliothèques), documentation abondante, contrôle fin du sommeil profond, GxEPD2 gère cet écran | un peu plus lourd à prendre en main |
| B | MicroPython | interactif, très pédagogique | pilotes de l'écran 3 couleurs moins fiables, plus gourmand en énergie |
| C | ESPHome | sans code, natif Home Assistant | cache le fonctionnement, contraire au but d'apprendre |

**Choix de Léo : A.** Il a d'abord demandé la différence avec l'Arduino IDE.
Il a retenu PlatformIO pour les bibliothèques déclarées dans le projet et le dépôt reproductible.
ESPHome reste une option pour la future étape domotique.

## Architecture du programme (v1)

Le cycle tourne en boucle, sans jamais rester allumé :

1. Réveil (minuterie de sommeil profond).
2. Lecture du capteur (température, humidité, pression).
3. Si les valeurs ont assez changé depuis le dernier affichage (ou si le dernier
   rafraîchissement est trop ancien), on redessine l'écran, puis on le met en veille.
4. Sommeil profond pendant N minutes.

Les dernières valeurs affichées sont gardées dans la mémoire RTC, qui survit au
sommeil profond, pour décider s'il faut redessiner. Moins on redessine, plus la
batterie dure : un rafraîchissement 3 couleurs coûte ~15 s d'activité.

**Bibliothèques prévues** : `zinggjm/GxEPD2` (écran, classe attendue
`GxEPD2_290_C90c`, à confirmer au jalon 1), `adafruit/Adafruit AHTX0`,
`adafruit/Adafruit BMP280 Library`.

## Alimentation et autonomie

Montage prévu : LiPo → TP4056 (B+/B−) → sortie OUT+/OUT− → broche 5V de la Super
Mini (son régulateur 3,3 V alimente l'ESP, l'écran et le capteur).

Estimation **à mesurer** au jalon 4 (ordre de grandeur, pas une promesse) :

| Poste | Hypothèse | Par jour |
|---|---|---|
| Sommeil (ESP + régulateur + écran + capteur) | ~60 µA | ~1,4 mAh |
| Réveils de lecture | toutes les 5 min, 0,2 s à 20 mA | ~0,3 mAh |
| Rafraîchissements écran | ~2 par heure, 15 s à 10 mA | ~2 mAh |
| **LED rouge d'alimentation** | ~1,5 mA en permanence | **~36 mAh** |

Sans la LED rouge : environ 4 mAh par jour, donc **plusieurs mois** avec une batterie de 1000 mAh.
Avec la LED : environ un mois.

**La LED rouge.** Elle est câblée directement sur l'alimentation, sans passer par une broche
de l'ESP : aucun programme ne peut l'éteindre. Léo juge le dessoudage trop risqué sur une
carte aussi petite. Démarche retenue :
1. **Mesurer d'abord** (au multimètre, chez l'ami). Sur batterie, on vérifie si elle s'allume
   et ce qu'elle consomme vraiment. Selon où elle est branchée, elle peut même rester éteinte
   quand on alimente par la broche 5V sans USB.
2. Si elle consomme vraiment, les options du moins au plus invasif :
   - accepter et prendre une batterie plus grosse ;
   - **casser la LED** avec une pince fine ou un cutter : pas besoin de dessouder proprement
     un composant qu'on ne garde pas, et elle est en surface, loin de la puce ;
   - couper au cutter la piste ou la résistance qui l'alimente.

   La décision revient à Léo, une fois la mesure en main.

## Jalons

Chaque jalon = un objectif, une notion apprise, un test de Léo.

| # | Objectif | Notion | Test de Léo |
|---|---|---|---|
| 0 | Dépôt Git + GitHub, PlatformIO installé par Léo, **la LED bleue écrit un mot en morse** choisi par Léo | compiler, téléverser, moniteur série, mode flash | la LED clignote le mot, un message s'affiche dans le moniteur série |
| 1 | **« Hello World » sur l'écran**, en noir puis un mot en rouge | SPI, rôle des broches BUSY/DC/RST, tampon d'image, rafraîchissement | le texte apparaît, Léo explique pourquoi l'écran clignote, débranche l'USB et constate que l'image reste |
| 2 | Brancher le capteur, scanner le bus I²C, afficher les mesures dans le moniteur série | I²C, adresses (AHT20 = 0x38, BMP280 = 0x76/0x77), résistances de tirage | le scan trouve les deux adresses, **l'humidité grimpe quand Léo souffle sur le capteur** |
| 3 | **Premier vrai thermomètre** : les mesures sur l'écran, mise en page v1 | dessin de texte et de formes, polices | les valeurs à l'écran suivent celles du moniteur série |
| 4 | Sommeil profond + rafraîchissement seulement si nécessaire, mesure de consommation | sommeil profond, mémoire RTC, budget énergétique | l'appareil dort, se réveille, met à jour l'écran ; consommation mesurée et comparée à l'estimation |
| 5 | **Sans fil à la patte** : TP4056 + LiPo, tension de la batterie via un pont diviseur sur une entrée analogique, niveau affiché | alimentation, pont diviseur, CAN | l'appareil tourne débranché, le niveau de batterie s'affiche |
| 6 | Boîtier (partie de Léo) : modéliser dans Fusion, imprimer, assembler | conception 3D, tolérances | tout rentre, l'USB-C du TP4056 reste accessible, le capteur est ventilé |
| Plus tard | Domotique (ESPHome/MQTT/Home Assistant), tendance de pression, min/max | — | — |

## Points laissés au constructeur (calls de Claude, révisables)

- **Brochage exact.** Éviter les broches de démarrage GPIO2, GPIO8 et GPIO9 (cette dernière porte le bouton BOOT).
  Broches disponibles sur la Super Mini : GPIO0 à 10, 20 et 21.
  Proposition de départ : écran sur SCK=4, MOSI=6, CS=7, DC=1, RST=3, BUSY=10 ;
  capteur (I²C) sur SDA=20, SCL=21 ; mesure de la batterie sur GPIO0, une entrée analogique.
  À figer aux jalons 1-2. **Bouton de réveil sur GPIO5** : seules les GPIO0 à 5 peuvent réveiller
  le C3 depuis le sommeil profond.
  Bilan (2026-12-06) : 10 broches utilisées sur 13 ; il reste GPIO2, 8 et 9, toutes des broches
  de démarrage. Un capteur I²C de plus ne coûte aucune broche (bus partagé, une adresse par
  composant). Pas besoin d'une autre carte.
- **Mesure de la batterie (jalon 5)** : pont diviseur **2 × 1 MΩ** entre B+ et GND, point milieu
  sur GPIO0, **100 nF** en parallèle sur la résistance du bas.
  - Le pont divise par 2 : 4,2 V → 2,1 V, sous la plage utile de l'ADC du C3 (~2,5 V).
  - 1 MΩ plutôt que 10 ou 100 kΩ : le pont consomme en permanence, ~2 µA au lieu de 210 ou 21 µA.
  - Le 100 nF sert de réservoir : à travers 500 kΩ, le condensateur d'échantillonnage de
    l'ADC ne se chargerait pas à temps.
  - Logiciel : `analogReadMilliVolts()` (calibration usine), moyenne de plusieurs lectures,
    × 2, mesure **avant** le rafraîchissement de l'écran (la chute de tension sous charge
    fausse la lecture).
  - Conversion tension → niveau par une table interpolée par morceaux (courbe LiPo non
    linéaire, plateau vers 3,7–3,8 V), affichée en 4 ou 5 barres plutôt qu'en %.
  - Pendant la charge, la tension ne dit rien du niveau : lire la broche CHRG du TP4056 si
    on veut l'afficher (optionnel).
- **Intervalle de réveil et seuils de redessin** : décidés avec Léo au jalon 4.
  Les valeurs du tableau d'autonomie (5 min, ~2 rafraîchissements par heure) ne servent
  qu'à l'estimation. Le principe, lui, est acquis : sommeil profond entre deux réveils, et
  l'écran e-paper ne consomme rien entre deux mises à jour.
- **Mise en page v1** : grosse température, humidité en dessous, pression en petit,
  rouge réservé aux alertes (seuils à définir). On l'affinera ensemble au jalon 3.
- **Capacité de la batterie** : décidée avec le boîtier (jalon 6) ; Fusion 360 pour la CAO.
- **Dépôt GitHub public**, README en anglais (convention des dépôts publics de Léo).
  Nom retenu : `inkstation` (une mini-station sur encre électronique).

## Risques connus

- **Classe GxEPD2.** Si `GxEPD2_290_C90c` n'affiche rien de correct, essayer les autres classes 2,9" tricolores.
- **Broches de démarrage (GPIO2/8/9).** Un mauvais niveau au démarrage empêche le programme de démarrer.
- **Super Mini sur USB et batterie en même temps.** Vérifier au multimètre s'il y a une diode entre le
  VBUS de l'USB et la broche 5V avant de brancher les deux ensemble.
- **Sécurité LiPo.** Ne jamais court-circuiter, ne pas percer, respecter la polarité du TP4056.
- **Mesures faussées.** L'auto-échauffement de l'ESP peut fausser la température si le capteur est
  collé à la carte : le boîtier doit l'isoler et le ventiler.
