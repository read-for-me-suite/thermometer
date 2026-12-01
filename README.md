# ThermoWifi — Thermomètre WiFi ESP32 + DS18B20

**Projet Read For Me — machine à lire multifonction open source**  
Version 2026.4.2 — 2026-12-01

D'après le projet initial **ThermoWifi_MHK** de My Human Kit — IMT 2025 (versions 1.0 à 1.8).
Depuis 2026.4.1, le firmware suit la numérotation de la machine à lire (année.trimestre.révision).

> **Fait partie de la suite Read For Me** — <https://github.com/read-for-me-suite>
>
> - Machine à lire (Raspberry Pi 5) qui interroge ce thermomètre :
>   <https://github.com/read-for-me-suite/Read_For_Me>
> - Contrat d'interface : `GET http://thermo.local/api` renvoie la température en texte brut
>   (ex. `22.5`), ou `-999.0` en cas d'erreur capteur.
> - Prérequis côté Pi : hotspot `RPI-HOTSPOT` et service `hotspot-watchdog.service`
>   (voir la section « Reconnexion » ci-dessous).
> - Testé avec : Read_For_Me branche `version-2026.4` (commit 2950980).

---

## Description

L'ESP32 WROOM-32D se connecte au hotspot Wi-Fi du Raspberry Pi 5 (`RPI-HOTSPOT`)
et expose la température mesurée par un capteur DS18B20 via un serveur HTTP :

| Route | Usage | Réponse |
|-------|-------|---------|
| `GET /` | Interface web (navigateur) | Page HTML, actualisation 5s |
| `GET /api` | Script Python Pi 5 | Texte brut : `"22.5"` |

Le nom mDNS `thermo` permet d'accéder via `http://thermo.local` sans connaître l'IP.

---

## Structure du projet PlatformIO

```
ThermoWifi/
├── platformio.ini          # Configuration PlatformIO (carte, bibliothèques, baud)
├── include/
│   └── config.h            # Toutes les constantes modifiables (SSID, GPIO, port...)
├── src/
│   └── main.cpp            # Code source principal
└── README.md               # Ce fichier
```

---

## Matériel requis

- **ESP32 WROOM-32D** (module générique 38 broches)
- **Capteur DS18B20** (sonde température -55°C à +125°C)
- **Résistance 4.7 kΩ** entre DATA et 3.3V (pull-up obligatoire)

### Câblage DS18B20

```
DS18B20        ESP32 WROOM-32D
  VCC    →     3.3V
  GND    →     GND
  DATA   →     GPIO 4   (+ résistance 4.7kΩ vers 3.3V)
```

---

## Configuration (à adapter à votre réseau)

Modifiez **uniquement** le fichier `include/config.h` :

```cpp
#define WIFI_SSID       "RPI-HOTSPOT"   // SSID du hotspot Pi 5
#define WIFI_PASSWORD   "Test12345678"  // Mot de passe (= PASSPHRASE dans le script bash)
#define MDNS_HOSTNAME   "thermo"        // Nom mDNS → http://thermo.local
#define ONE_WIRE_BUS_PIN  4             // Broche GPIO du DS18B20
```

⚠️ `WIFI_SSID` et `WIFI_PASSWORD` doivent correspondre exactement aux variables
`SSID` et `PASSPHRASE` du script `PI_5_Wifi_Hot_Spot_configuration.sh`.

### Réglages de connexion Wi-Fi (depuis la v1.7)

Toujours dans `include/config.h` :

```cpp
#define WIFI_CONNECT_MAX_ATTEMPTS   3       // Nombre de tentatives au démarrage
#define WIFI_CONNECT_TIMEOUT_MS     15000    // Timeout par tentative (ms)
#define WIFI_RETRY_DELAY_MS         2000     // Pause entre deux tentatives (ms)
#define WIFI_BACKGROUND_RETRY_MS    30000    // Fréquence des essais de fond après abandon (ms)
```

Si les `WIFI_CONNECT_MAX_ATTEMPTS` tentatives échouent au démarrage, l'ESP32
ne reste plus bloqué : le capteur DS18B20 et le serveur HTTP démarrent quand
même, et une reconnexion est retentée en arrière-plan toutes les
`WIFI_BACKGROUND_RETRY_MS` millisecondes (voir la sortie série ci-dessous).

---

## Installation et utilisation (PlatformIO)

### Prérequis

- [Visual Studio Code](https://code.visualstudio.com/) + extension **PlatformIO IDE**
- ou **PlatformIO CLI** : `pip install platformio`

### Commandes

```bash
# Ouvrir le dossier ThermoWifi dans VSCode puis :

# Compiler uniquement
pio run

# Compiler et flasher l'ESP32 (branché en USB)
pio run --target upload

# Ouvrir le moniteur série (115200 baud)
pio device monitor

# Compiler + flasher + moniteur série en une commande
pio run --target upload && pio device monitor
```

---

## Sortie série au démarrage (moniteur PlatformIO)

```
==================================================
  THERMOWIFI 2026.4.2 - Read For Me
  (d'apres le projet My Human Kit - IMT 2025)
  ESP32 WROOM-32D + Capteur DS18B20
==================================================

==================================================
  CONFIGURATION RESEAU
==================================================
  SSID recherche  : RPI-HOTSPOT
  Mot de passe    : Test12345678
  Nom mDNS        : http://thermo.local
  Port HTTP       : 80
--------------------------------------------------

==================================================
  DIAGNOSTIC CAPTEUR DS18B20
==================================================
  Broche GPIO OneWire : 4
  Capteurs detectes sur le bus : 1
  Adresse ROM du capteur[0] : 28:FF:3A:12:34:56:78:9A
  Type capteur      : DS18B20 (famille 0x28) [OK]
  Premiere mesure en cours...
  Premiere temperature   : 22.5 degC  [OK]
--------------------------------------------------

==================================================
  CONNEXION WI-FI
==================================================
  Mode         : Station (client Wi-Fi)
  SSID cible   : RPI-HOTSPOT
  Mot de passe : Test12345678
  Tentatives prevues : 3
--------------------------------------------------
  --- Tentative 1/3 ---
........
  [OK] Connexion Wi-Fi etablie !
  Tentative reussie : 1/3
  IP obtenue   : 192.168.50.23
  Passerelle   : 192.168.50.1
  RSSI (signal): -52 dBm
--------------------------------------------------

==================================================
  SERVEUR HTTP DEMARRE
==================================================
  Interface Web : http://thermo.local/
  API Python    : http://thermo.local/api
  Via IP directe: http://192.168.50.23/api
  Capteur DS18B20 : pret
==================================================
```

### En cas d'échec de connexion (hotspot Pi 5 éteint ou hors de portée)

```
  --- Tentative 1/3 ---
  [STATUS] WiFi.status() = 6 (DISCONNECTED - tentative en cours)
........................................
  [ECHEC] Tentative 1/3 : delai depasse sans connexion (WL_CONNECTED non atteint).
  Nouvelle tentative dans 2 s...
  --- Tentative 2/3 ---
  ...
  --- Tentative 3/3 ---
  ...
--------------------------------------------------
  [ABANDON] Wi-Fi indisponible apres toutes les tentatives.
  Verifiez :
    - Le hotspot Wi-Fi du Pi 5 (RPI-HOTSPOT) est-il actif ?
    - WIFI_SSID / WIFI_PASSWORD (config.h) sont-ils corrects ?
    - L'ESP32 est-il a portee radio du hotspot ?
  Le systeme continue en mode degrade :
    - Capteur DS18B20 et serveur HTTP demarrent quand meme
    - Une nouvelle tentative de connexion aura lieu en tache
      de fond toutes les 30 s (voir loop()).
==================================================
```

Une fois le hotspot rétabli, la reconnexion en tâche de fond aboutit
automatiquement (sans redémarrage de l'ESP32) et le message
`[WIFI] Connexion (re)etablie !` apparaît dans les logs.

---

## Test depuis le Raspberry Pi 5

```bash
# Test API (température brute)
curl http://thermo.local/api
# → 22.5

# Test avec IP directe (si mDNS ne fonctionne pas)
curl http://192.168.50.23/api

# Script de diagnostic complet
python3 test_esp32.py
```

---

## Dépannage

| Symptôme | Cause probable | Solution |
|----------|----------------|----------|
| `Aucun capteur DS18B20 trouve` | Câblage | Vérifier GPIO 4, pull-up 4.7kΩ |
| `[ABANDON] Wi-Fi indisponible` (apres 3 tentatives) | SSID/MDP incorrect ou hotspot éteint/hors de portée | Vérifier `config.h` et `PI_5_Wifi_Hot_Spot_configuration.sh` ; l'ESP32 réessaie seul toutes les 30s, pas besoin de redémarrer |
| `http://thermo.local` inaccessible | avahi-daemon inactif | `sudo systemctl start avahi-daemon` sur le Pi 5 |
| Valeur API = `-999.0` | Erreur capteur pendant mesure | Vérifier alimentation DS18B20 |

---

## Reconnexion après un redémarrage de l'ESP32 (2026.4.2)

**Symptôme** : après un reset, une coupure ou un flashage de l'ESP32, alors que le hotspot
du Pi 5 est resté actif, l'ESP32 n'arrive plus à se connecter (`WiFi.status() = 4`) et le
journal hostapd du Pi reste vide.

**Cause** : la puce Wi-Fi du Pi 5 garde l'ancienne association de l'ESP32 (entrée « fantôme »,
visible avec `iw dev wlan0 station dump`). Les essais de l'ESP32 la maintiennent active, elle
n'expire donc jamais, et l'échange de clés WPA2 n'a jamais lieu.

**Correction côté Raspberry Pi 5** : le service `hotspot-watchdog.service` du dépôt Read For Me
(script `Activate_wifi_hotspot/hotspot_station_watchdog.sh`) contrôle toutes les 20 s chaque
appareil connecté au hotspot (bail DHCP + réponse ARP) et supprime l'association fantôme après
3 échecs consécutifs. L'ESP32 se reconnecte alors seul, environ 1 min 15 après le redémarrage.

**Pourquoi pas dans le firmware ?** Essayé en 2026.4.1 : la puce du Pi ignore même les demandes
d'authentification de l'ESP32, qui n'est donc jamais associé et ne peut envoyer aucune
désauthentification. Le firmware se contente de réessayer toutes les 30 s et affiche la raison
des échecs (`[WIFI] Deconnexion, raison 2 : AUTH_EXPIRE` dans ce cas), sans répétition inutile.

**Déblocage manuel côté Pi** (si besoin) :

```bash
sudo iw dev wlan0 station del 88:13:bf:6a:9f:1c
```

(remplacer par l'adresse MAC affichée par l'ESP32 au démarrage).
