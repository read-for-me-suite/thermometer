// =============================================================================
// Module      : main.cpp
// Description : Thermomètre WiFi sur ESP32 WROOM-32D avec capteur DS18B20.
//
//               Fonctionnement général :
//               1. Au démarrage (setup) :
//                  a. Initialise la liaison série et affiche les paramètres
//                     de configuration (SSID, mot de passe, broche capteur)
//                  b. Teste la présence du capteur DS18B20 sur le bus OneWire
//                     et effectue une première mesure de température
//                  c. Connecte l'ESP32 au hotspot Wi-Fi du Raspberry Pi 5
//                  d. Active le service mDNS (http://thermo.local)
//                  e. Démarre le serveur HTTP avec deux routes :
//                       GET /     → page HTML pour navigateur (humain)
//                       GET /api  → valeur brute texte pour script Python
//
//               2. En boucle (loop) :
//                  - Traitement des requêtes HTTP entrantes
//                  - Surveillance de l'état de la connexion Wi-Fi
//
// Matériel    : ESP32 WROOM-32D
//               Capteur DS18B20 sur GPIO 4
//               Résistance pull-up 4.7 kΩ entre DATA et 3.3V (obligatoire)
//
// Réseau      : Client Wi-Fi WPA2 sur hotspot "RPI-HOTSPOT" (Raspberry Pi 5)
//               IP attribuée par DHCP dans la plage 192.168.50.10-100
//               Serveur HTTP port 80
//
// Sorties série importantes (115200 baud) :
//   - Paramètres réseau (SSID, mot de passe masqué, broche capteur)
//   - Résultat du test du capteur DS18B20 (présent / absent)
//   - Première mesure de température
//   - IP obtenue après connexion Wi-Fi
//   - URLs d'accès (web et API)
//
// Dépendances (gérées par PlatformIO via platformio.ini) :
//   - paulstoffregen/OneWire         ^2.3.8
//   - milesburton/DallasTemperature  ^3.11.0
//   - WiFi, WebServer, ESPmDNS       (inclus dans le framework Arduino ESP32)
//
// Projet      : Read For Me - machine à lire multifonction open source
//               (thermomètre Wi-Fi associé à la machine à lire Raspberry Pi 5)
// Origine     : projet initial My Human Kit - IMT 2025 (ThermoWifi_MHK v1.0
//               à v1.8). À partir de 2026.4.1, le firmware suit la
//               numérotation de la machine à lire (année.trimestre.révision).
// =============================================================================
// __version__ = "2026.4.2"
// __date__    = "2026-12-01"
// Modifications v1.1 : Migration .ino → PlatformIO, diagnostic série complet
// Modifications v1.2 : Timeout 30s, scan Wi-Fi, corrections loop()/mDNS
// Modifications v1.3 : Timeout 120s, affichage WiFi.status() (diagnostic)
// Modifications v1.4 : Suppression scan (bloquait SDK), WiFi.persistent(false)
// Modifications v1.5 : Timeout 5s, connexion gérée dans loop()
// Modifications v1.6 : Suppression complète du timeout dans connectWifi().
//   Le DHCP ACK arrive bien (confirmé logs dnsmasq Pi 5) mais le SDK ESP32
//   peut mettre jusqu'à 20s pour traiter la réponse et passer WL_CONNECTED.
//   Tout timeout provoquait un reboot qui réinitialisait le cycle depuis zéro.
//   ieee80211n=1 activé sur hostapd → association maintenant instantanée.
// Modifications v1.7 : Constat terrain (console PlatformIO/PuTTY) : le
//   capteur DS18B20 est détecté et mesuré correctement, mais la connexion
//   Wi-Fi reste bloquée indéfiniment (boucle sans fin de v1.6) sans jamais
//   atteindre WL_CONNECTED ni afficher de message d'échec exploitable.
//   connectWifi() est réécrite pour effectuer un nombre fini de tentatives
//   (WIFI_CONNECT_MAX_ATTEMPTS, config.h), chacune bornée par un timeout
//   (WIFI_CONNECT_TIMEOUT_MS) et séparée par une pause (WIFI_RETRY_DELAY_MS).
//   Un message de résultat explicite est désormais toujours affiché :
//   connexion réussie (avec numéro de la tentative gagnante) ou abandon
//   après épuisement des tentatives. En cas d'abandon, le programme ne
//   bloque plus : le capteur et le serveur HTTP démarrent quand même, et
//   loop() retente périodiquement la connexion en tâche de fond
//   (WIFI_BACKGROUND_RETRY_MS) sans jamais geler le traitement HTTP.
// Modifications v1.8 : Constat terrain du 01/12/2026 (journaux PuTTY +
//   hostapd du Pi 5) :
//   a) ESP32 démarré alors que le hotspot est DÉJÀ actif : aucune trame
//      n'atteint le Pi, WiFi.status() reste à 6 pendant toutes les
//      tentatives. Cause : WiFi.disconnect(true, true) ÉTEINT la radio et
//      WiFi.begin(), appelé 100 ms après, est ignoré par le SDK.
//      → la radio n'est plus éteinte entre deux tentatives
//        (WiFi.disconnect(false, false)) et la première tentative ne fait
//        plus de déconnexion préalable.
//   b) La tentative de fond (toutes les 30 s) coupait une association en
//      cours d'établissement (ESP32 associé, en attente de son adresse IP).
//      → avant chaque tentative de fond, on vérifie si l'ESP32 est déjà
//        associé au point d'accès (isAssociatedToAp()) : si oui, on attend.
//   c) Économie d'énergie Wi-Fi désactivée (WiFi.setSleep(false)), cause
//      connue de connexions difficiles sur ESP32.
// Modifications 2026.4.1 (ex-v1.9) : CAUSE RÉELLE du défaut de reconnexion,
//   identifiée le 01/12/2026 à l'aide de "iw dev wlan0 station dump" :
//   ENTRÉE « FANTÔME » DANS LA TABLE DES STATIONS DU POINT D'ACCÈS DU PI 5.
//   1. Quand l'ESP32 redémarre sans s'être déconnecté proprement (reset,
//      coupure d'alimentation, flashage), il n'envoie aucun message de
//      départ au Pi 5. La puce Wi-Fi du Pi 5 (pilote brcmfmac, qui gère
//      elle-même les associations) garde donc l'ancienne association.
//      Constaté : "connected time: 8037 seconds" alors que l'ESP32 avait
//      été redémarré plusieurs fois entre-temps.
//   2. À son retour, l'ESP32 (même adresse MAC) est vu par la puce comme
//      déjà associé : elle n'en informe pas hostapd (journal hostapd vide),
//      l'échange de clés WPA2 n'a jamais lieu, et l'ESP32 échoue avec
//      WiFi.status() = 4 (CONNECT_FAILED).
//   3. Les essais répétés de l'ESP32 maintiennent l'entrée « active »
//      côté Pi ("inactive time: 1000 ms") : elle n'expire donc jamais.
//   4. Preuve : "sudo iw dev wlan0 station del 88:13:bf:6a:9f:1c" sur le
//      Pi 5 → reconnexion immédiate (associated + handshake + IP).
//   5. Le message v1.8 « Associé au point d'accès, attente de l'adresse
//      IP » était donc trompeur : l'ESP32 est bien associé au niveau radio,
//      mais il n'obtiendra JAMAIS d'adresse IP. Et la v1.8 attendait sans
//      rien faire, ce qui entretenait le blocage.
//   Correction (côté ESP32 uniquement, aucune modification du Pi 5) :
//   → si l'ESP32 est trouvé associé SANS adresse IP lors de
//     WIFI_ASSOC_NO_IP_MAX_CHECKS contrôles de fond consécutifs (config.h,
//     2 contrôles = au moins 30 s, alors qu'un DHCP normal prend quelques
//     secondes), il se déconnecte EXPLICITEMENT pendant qu'il est encore
//     associé. Le SDK envoie alors une trame de désauthentification au
//     point d'accès, ce qui doit supprimer l'entrée fantôme ; la tentative
//     suivante repart sur une table propre.
//   → diagnostic : chaque déconnexion Wi-Fi affiche désormais son code de
//     raison (événement ARDUINO_EVENT_WIFI_STA_DISCONNECTED), pour vérifier
//     sur le terrain ce que voit l'ESP32.
//   → renommage : ThermoWifi_MHK devient ThermoWifi (bannière série, titre
//     de la page web, platformio.ini) ; le crédit d'origine est conservé.
//   RÉSULTAT DU TEST (01/12/2026, 14:10) : ÉCHEC de la désauthentification.
//   Les codes de raison affichés (suite de « 2 : AUTH_EXPIRE ») ont montré
//   que la puce du Pi ignore même les demandes d'AUTHENTIFICATION de
//   l'ESP32 : celui-ci n'est donc jamais réellement associé, et
//   isAssociatedToAp() (esp_wifi_sta_get_ap_info) renvoyait un faux positif.
//   Sans association, le SDK n'envoie aucune désauthentification.
// Modifications 2026.4.2 : nettoyage après la validation du correctif
//   CÔTÉ PI (01/12/2026) :
//   → le déblocage est assuré par le Raspberry Pi 5 : le service
//     hotspot-watchdog.service (script hotspot_station_watchdog.sh du dépôt
//     Read For Me) contrôle toutes les 20 s chaque appareil connecté au
//     hotspot (bail DHCP + réponse ARP) et supprime l'association fantôme
//     après 3 échecs consécutifs. Testé : reset de l'ESP32 → reconnexion
//     automatique en un peu plus d'une minute. L'ESP32 n'a donc rien de
//     particulier à faire : il doit seulement continuer à réessayer.
//   → SUPPRIMÉ : isAssociatedToAp(), le compteur assocWithoutIpChecks, la
//     désauthentification explicite et WIFI_ASSOC_NO_IP_MAX_CHECKS
//     (config.h). Ces éléments reposaient sur un faux signal et
//     n'affichaient que des messages trompeurs.
//   → La tentative de fond redevient simple : toutes les
//     WIFI_BACKGROUND_RETRY_MS, déconnexion SANS éteindre la radio puis
//     WiFi.begin() (acquis v1.8 conservé).
//   → CONSERVÉ : l'affichage des codes de raison de déconnexion, qui a
//     permis le diagnostic. Pour ne pas inonder la console (des centaines
//     de « AUTH_EXPIRE » identiques), une raison n'est affichée qu'à son
//     PREMIER passage, puis une fois toutes les WIFI_REASON_REPEAT_LOG_EVERY
//     répétitions (config.h), avec le nombre de répétitions.
// =============================================================================

// --- Bibliothèques du framework Arduino (incluses dans ESP32 Arduino Core) ---
#include <Arduino.h>      // Base Arduino : Serial, delay, String, etc.
#include <WiFi.h>         // Gestion du Wi-Fi ESP32
#include <WebServer.h>    // Serveur HTTP léger
#include <ESPmDNS.h>      // Service mDNS (résolution thermo.local)
#include <esp_wifi.h>     // Codes de raison de déconnexion (WIFI_REASON_*), 2026.4.1

// --- Bibliothèques externes (téléchargées par PlatformIO) ---
#include <OneWire.h>            // Protocole bus 1-Wire
#include <DallasTemperature.h>  // Gestion capteur DS18B20

// --- Configuration du projet ---
#include "config.h"   // Toutes les constantes modifiables par l'utilisateur

// =============================================================================
// OBJETS GLOBAUX
// =============================================================================

/// Bus OneWire sur la broche définie dans config.h (GPIO 4 par défaut)
OneWire oneWire(ONE_WIRE_BUS_PIN);

/// Gestionnaire des capteurs de température sur le bus OneWire
DallasTemperature sensors(&oneWire);

/// Serveur HTTP sur le port défini dans config.h (80 par défaut)
WebServer server(HTTP_SERVER_PORT);

// =============================================================================
// VARIABLES D'ÉTAT GLOBALES
// =============================================================================

/// Dernière température lue en °C.
/// Initialisée à SENSOR_ERROR_VALUE (-999.0) jusqu'à la première lecture valide.
float currentTemp = SENSOR_ERROR_VALUE;

/// Indique si le capteur DS18B20 a été détecté au démarrage.
/// Mis à true uniquement si au moins un capteur est trouvé sur le bus OneWire.
bool sensorDetected = false;

/// Indicateur pour n'afficher le message "Connecté au Wi-Fi" qu'une seule fois
/// par session de connexion (évite le spam série en cas de reconnexion).
bool wifiConnectedOnce = false;

/// v1.7 - Vrai si connectWifi() a épuisé toutes ses tentatives dans setup()
/// sans succès. Déclenche les tentatives de reconnexion périodiques de
/// loop() (voir attemptBackgroundWifiReconnect()). Remis à false dès que
/// la connexion aboutit, pour arrêter les tentatives de fond.
bool wifiNeedsBackgroundRetry = false;

/// v1.7 - Horodatage (millis()) de la dernière tentative de reconnexion
/// Wi-Fi déclenchée en tâche de fond depuis loop(). Sert à espacer les
/// tentatives de WIFI_BACKGROUND_RETRY_MS sans bloquer la boucle principale.
uint32_t lastBackgroundRetryMs = 0;

/// 2026.4.2 - Dernier code de raison de déconnexion affiché (0 = aucun).
/// Sert à n'afficher une raison qu'à son premier passage (voir
/// onWifiStaDisconnected()). Remis à 0 à chaque connexion réussie, pour que
/// la prochaine panne soit de nouveau affichée en entier.
/// « volatile » : modifiée par la tâche des événements Wi-Fi ET par loop().
volatile uint8_t lastDisconnectReason = 0;

/// 2026.4.2 - Nombre de répétitions consécutives de lastDisconnectReason.
volatile uint32_t disconnectReasonRepeats = 0;

// =============================================================================
// FONCTIONS UTILITAIRES - DIAGNOSTIC SÉRIE
// =============================================================================

/**
 * @brief Affiche une ligne de séparation sur la sortie série.
 *
 * Utilisée pour délimiter visuellement les sections du log de démarrage.
 */
static void printSeparator() {
    Serial.println(F("--------------------------------------------------"));
}

/**
 * @brief Affiche une ligne de séparation double (titre de section).
 */
static void printDoubleSeparator() {
    Serial.println(F("=================================================="));
}

// =============================================================================
// FONCTIONS DE DIAGNOSTIC AU DÉMARRAGE
// =============================================================================

/**
 * @brief Affiche les paramètres de configuration réseau sur la sortie série.
 *
 * Permet de vérifier visuellement, depuis le moniteur série (PlatformIO),
 * que le SSID et le mot de passe correspondent bien à la configuration
 * du hotspot du Raspberry Pi 5.
 *
 * Le mot de passe est affiché en clair pour faciliter le débogage sur
 * un réseau local autonome. En production avec réseau public, masquer
 * les caractères centraux.
 */
static void printNetworkConfig() {
    printDoubleSeparator();
    Serial.println(F("  CONFIGURATION RESEAU"));
    printDoubleSeparator();
    Serial.print  (F("  SSID recherche  : "));
    Serial.println(WIFI_SSID);
    Serial.print  (F("  Mot de passe    : "));
    Serial.println(WIFI_PASSWORD);
    Serial.print  (F("  Nom mDNS        : http://"));
    Serial.print  (MDNS_HOSTNAME);
    Serial.println(F(".local"));
    Serial.print  (F("  Port HTTP       : "));
    Serial.println(HTTP_SERVER_PORT);
    printSeparator();
}

/**
 * @brief Teste la présence du capteur DS18B20 et effectue la première mesure.
 *
 * Séquence exécutée :
 *   1. Initialise le bus OneWire et la bibliothèque DallasTemperature
 *   2. Compte les capteurs détectés sur le bus
 *   3. Affiche l'adresse ROM du premier capteur trouvé (identifiant unique)
 *   4. Effectue une première mesure de température
 *   5. Met à jour les variables globales sensorDetected et currentTemp
 *
 * En cas d'absence de capteur, un message d'erreur clair est affiché
 * et sensorDetected reste false. Le serveur HTTP démarre quand même
 * mais renverra SENSOR_ERROR_VALUE (-999.0) sur /api.
 *
 * @note Cette fonction doit être appelée dans setup(), avant la connexion Wi-Fi,
 *       pour pouvoir diagnostiquer un problème capteur indépendamment du réseau.
 */
static void initAndTestSensor() {
    printDoubleSeparator();
    Serial.println(F("  DIAGNOSTIC CAPTEUR DS18B20"));
    printDoubleSeparator();
    Serial.print  (F("  Broche GPIO OneWire : "));
    Serial.println(ONE_WIRE_BUS_PIN);

    // Initialisation de la bibliothèque DallasTemperature
    sensors.begin();

    // Comptage des capteurs présents sur le bus OneWire
    uint8_t deviceCount = sensors.getDeviceCount();
    Serial.print(F("  Capteurs detectes sur le bus : "));
    Serial.println(deviceCount);

    if (deviceCount == 0) {
        // Aucun capteur trouvé : problème de câblage ou capteur absent
        Serial.println(F("  [ERREUR] Aucun capteur DS18B20 trouve !"));
        Serial.println(F("  Verifiez :"));
        Serial.println(F("    - Broche DATA du DS18B20 sur GPIO 4"));
        Serial.println(F("    - Resistance pull-up 4.7kOhm entre DATA et 3.3V"));
        Serial.println(F("    - Alimentation du capteur (VCC=3.3V, GND=GND)"));
        sensorDetected = false;
        currentTemp    = SENSOR_ERROR_VALUE;
        printSeparator();
        return;
    }

    // Au moins un capteur trouvé : lecture de son adresse ROM unique (8 octets)
    DeviceAddress sensorAddress;
    if (sensors.getAddress(sensorAddress, 0)) {
        Serial.print(F("  Adresse ROM du capteur[0] : "));
        // Affichage de l'adresse en hexadécimal (format standard DS18B20)
        for (uint8_t i = 0; i < 8; i++) {
            if (sensorAddress[i] < 0x10) {
                Serial.print(F("0"));   // Zéro de remplissage pour aligner les octets
            }
            Serial.print(sensorAddress[i], HEX);
            if (i < 7) Serial.print(F(":"));
        }
        Serial.println();
    }

    // Vérification du type de capteur (famille DS18B20 = code famille 0x28)
    if (sensors.validFamily(sensorAddress)) {
        Serial.println(F("  Type capteur      : DS18B20 (famille 0x28) [OK]"));
    } else {
        Serial.println(F("  [WARN] Type de capteur non reconnu comme DS18B20"));
    }

    sensorDetected = true;

    // --- Première mesure de température ---
    Serial.println(F("  Premiere mesure en cours..."));
    sensors.requestTemperatures();
    float firstTemp = sensors.getTempCByIndex(0);

    if (firstTemp == DEVICE_DISCONNECTED_C) {
        // Le capteur est vu sur le bus mais ne renvoie pas de mesure valide
        Serial.println(F("  [ERREUR] Premiere mesure invalide (DEVICE_DISCONNECTED)."));
        Serial.println(F("  Le capteur est detecte mais ne repond pas."));
        currentTemp    = SENSOR_ERROR_VALUE;
        sensorDetected = false;
    } else {
        currentTemp = firstTemp;
        Serial.print  (F("  Premiere temperature   : "));
        Serial.print  (currentTemp, 1);    // 1 décimale
        Serial.println(F(" degC  [OK]"));
    }

    printSeparator();
}

// =============================================================================
// CONNEXION AU RÉSEAU WI-FI
// =============================================================================

/**
 * @brief Attend la connexion Wi-Fi jusqu'à WL_CONNECTED ou expiration du délai.
 *
 * Fonction utilitaire interne à connectWifi() : affiche une progression
 * (points + code de statut WiFi.status() dès qu'il change) et sort dès que
 * la connexion est établie OU que timeoutMs millisecondes se sont écoulées,
 * selon la première éventualité.
 *
 * @param timeoutMs Durée maximale d'attente pour cette tentative, en ms.
 * @return true si WL_CONNECTED a été atteint avant expiration, false sinon.
 *
 * @note Utilise millis() (et non un compteur de boucles) pour un timeout
 *       fiable quel que soit le temps réellement passé dans chaque delay().
 */
static bool waitForWifiConnection(uint32_t timeoutMs) {
    // Codes retournés par WiFi.status() (SDK ESP32 Arduino) :
    //   0 = WL_IDLE_STATUS      : SDK en attente, normal en début de connexion
    //   1 = WL_NO_SSID_AVAIL    : SSID non trouvé
    //   3 = WL_CONNECTED        : connexion établie avec IP valide [OK]
    //   4 = WL_CONNECT_FAILED   : échec d'authentification (mauvais mot de passe)
    //   5 = WL_CONNECTION_LOST  : connexion perdue en cours de tentative
    //   6 = WL_DISCONNECTED     : déconnecté, tentative en cours
    const uint32_t startMs    = millis();
    uint8_t        lastStatus = 255;   // Valeur impossible pour forcer le 1er affichage
    uint32_t       dotCount   = 0;     // Compteur de points pour retour à la ligne

    while (WiFi.status() != WL_CONNECTED) {
        // Sortie par timeout : on rend la main à connectWifi() pour que
        // celle-ci décide de retenter ou d'abandonner. On ne bloque donc
        // jamais plus de timeoutMs millisecondes dans cette fonction.
        if (millis() - startMs >= timeoutMs) {
            Serial.println();
            return false;
        }

        delay(500);

        uint8_t currentStatus = WiFi.status();

        // Affichage du code de statut seulement s'il a changé
        if (currentStatus != lastStatus) {
            Serial.println();
            Serial.print(F("  [STATUS] WiFi.status() = "));
            Serial.print(currentStatus);
            switch (currentStatus) {
                case 0: Serial.println(F(" (IDLE - SDK en initialisation)")); break;
                case 1: Serial.println(F(" (NO_SSID_AVAIL - SSID introuvable)")); break;
                case 4: Serial.println(F(" (CONNECT_FAILED - echec auth WPA2)")); break;
                case 5: Serial.println(F(" (CONNECTION_LOST)")); break;
                case 6: Serial.println(F(" (DISCONNECTED - tentative en cours)")); break;
                default: Serial.println(F(" (code inconnu)")); break;
            }
            lastStatus = currentStatus;
            dotCount   = 0;
        }

        // Un point toutes les 500ms, retour à la ligne tous les 40 points
        Serial.print(F("."));
        dotCount++;
        if (dotCount >= 40) {
            Serial.println();
            dotCount = 0;
        }
    }

    return true;   // WL_CONNECTED atteint avant expiration du délai
}

/**
 * @brief Traduit un code de raison de déconnexion Wi-Fi en texte court.
 *
 * 2026.4.1 - Outil de diagnostic. Les codes 1 à 99 sont ceux de la norme
 * IEEE 802.11 (souvent envoyés par le point d'accès), les codes 200 et
 * plus sont propres au SDK ESP32 (esp_wifi_types.h). Seuls les codes
 * utiles à notre diagnostic sont nommés ; les autres affichent « autre ».
 *
 * @param reason Code de raison fourni par l'événement de déconnexion.
 * @return Chaîne constante décrivant la raison (en ROM, jamais nullptr).
 */
static const char* wifiReasonToText(uint8_t reason) {
    switch (reason) {
        case WIFI_REASON_AUTH_EXPIRE:              return "AUTH_EXPIRE (authentification expiree)";
        case WIFI_REASON_AUTH_LEAVE:               return "AUTH_LEAVE (desauthentification)";
        case WIFI_REASON_ASSOC_EXPIRE:             return "ASSOC_EXPIRE (association expiree)";
        case WIFI_REASON_ASSOC_LEAVE:              return "ASSOC_LEAVE (desassociation)";
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:   return "4WAY_HANDSHAKE_TIMEOUT (pas d'echange de cles WPA2)";
        case WIFI_REASON_BEACON_TIMEOUT:           return "BEACON_TIMEOUT (point d'acces perdu)";
        case WIFI_REASON_NO_AP_FOUND:              return "NO_AP_FOUND (SSID introuvable)";
        case WIFI_REASON_AUTH_FAIL:                return "AUTH_FAIL (echec authentification)";
        case WIFI_REASON_ASSOC_FAIL:               return "ASSOC_FAIL (echec association)";
        case WIFI_REASON_HANDSHAKE_TIMEOUT:        return "HANDSHAKE_TIMEOUT (echange de cles WPA2 expire)";
        case WIFI_REASON_CONNECTION_FAIL:          return "CONNECTION_FAIL (echec de connexion)";
        default:                                   return "autre";
    }
}

/**
 * @brief Gestionnaire d'événement : affiche la raison de chaque déconnexion.
 *
 * 2026.4.1 - Enregistré dans setup() via WiFi.onEvent() pour l'événement
 * ARDUINO_EVENT_WIFI_STA_DISCONNECTED. Il ne fait QUE de l'affichage
 * (aucune action sur le Wi-Fi). C'est lui qui a révélé le scénario de
 * l'entrée fantôme : une suite ininterrompue de « 2 : AUTH_EXPIRE » tant
 * que le Pi 5 garde l'ancienne association.
 *
 * 2026.4.2 - Anti-répétition : le SDK signale une déconnexion à chaque
 * essai raté, soit plusieurs par seconde. Une raison n'est donc affichée
 * qu'à son premier passage, puis toutes les WIFI_REASON_REPEAT_LOG_EVERY
 * répétitions avec leur nombre. Un changement de raison est toujours
 * affiché immédiatement.
 *
 * @param event Identifiant de l'événement (toujours STA_DISCONNECTED ici).
 * @param info  Données de l'événement ; seul le champ
 *              info.wifi_sta_disconnected.reason est utilisé.
 *
 * @note Appelé depuis la tâche système des événements Wi-Fi, et non depuis
 *       loop() : il doit rester court et ne jamais bloquer.
 */
static void onWifiStaDisconnected(arduino_event_id_t event, arduino_event_info_t info) {
    (void)event;   // Paramètre imposé par la signature, non utilisé
    const uint8_t reason = info.wifi_sta_disconnected.reason;

    if (reason == lastDisconnectReason) {
        // Même raison que la fois précédente : on compte, et on n'affiche
        // qu'un rappel périodique pour montrer que l'ESP32 essaie toujours.
        disconnectReasonRepeats = disconnectReasonRepeats + 1;
        if (disconnectReasonRepeats % WIFI_REASON_REPEAT_LOG_EVERY == 0) {
            Serial.print  (F("[WIFI] Deconnexion, raison "));
            Serial.print  (reason);
            Serial.print  (F(" repetee "));
            Serial.print  (disconnectReasonRepeats);
            Serial.println(F(" fois (essais toujours en cours)"));
        }
        return;
    }

    // Nouvelle raison : affichage complet et remise à zéro du compteur
    lastDisconnectReason    = reason;
    disconnectReasonRepeats = 1;
    Serial.print  (F("[WIFI] Deconnexion, raison "));
    Serial.print  (reason);
    Serial.print  (F(" : "));
    Serial.println(wifiReasonToText(reason));
}

/**
 * @brief Connecte l'ESP32 au hotspot Wi-Fi du Raspberry Pi 5.
 *
 * v1.7 : effectue au maximum WIFI_CONNECT_MAX_ATTEMPTS tentatives
 * (config.h). Chaque tentative est bornée par WIFI_CONNECT_TIMEOUT_MS
 * (délai raisonnable pour laisser le temps au SDK ESP32 de traiter
 * l'association WPA2 puis le DHCP ACK) et les tentatives sont séparées
 * d'une pause WIFI_RETRY_DELAY_MS.
 *
 * Un message de résultat est TOUJOURS affiché en sortie série à la fin :
 *   - en cas de succès : numéro de la tentative gagnante, IP, passerelle, RSSI
 *   - en cas d'échec des N tentatives : message d'abandon explicite,
 *     rappel des points à vérifier, et confirmation que le système continue
 *     en mode dégradé (voir @return et la variable globale
 *     wifiNeedsBackgroundRetry, positionnée par l'appelant dans setup()).
 *
 * @return true si la connexion a été établie (quelle que soit la tentative
 *         qui a réussi), false si les WIFI_CONNECT_MAX_ATTEMPTS tentatives
 *         ont toutes échoué.
 *
 * @note Ne bloque JAMAIS indéfiniment : la durée maximale possible de cette
 *       fonction est WIFI_CONNECT_MAX_ATTEMPTS * (WIFI_CONNECT_TIMEOUT_MS
 *       + WIFI_RETRY_DELAY_MS), soit environ 51s avec les valeurs par
 *       défaut (3 tentatives, 15s de timeout, 2s de pause).
 */
static bool connectWifi() {
    printDoubleSeparator();
    Serial.println(F("  CONNEXION WI-FI"));
    printDoubleSeparator();
    Serial.println(F("  Mode         : Station (client Wi-Fi)"));
    Serial.print  (F("  SSID cible   : "));
    Serial.println(WIFI_SSID);
    Serial.print  (F("  Mot de passe : "));
    Serial.println(WIFI_PASSWORD);
    Serial.print  (F("  Tentatives prevues : "));
    Serial.println(WIFI_CONNECT_MAX_ATTEMPTS);
    printSeparator();

    // --- Initialisation du SDK Wi-Fi (une seule fois, avant les tentatives) ---
    // WiFi.persistent(false) : ne pas sauvegarder les credentials en flash NVS.
    // Evite que d'anciens credentials corrompus persistent entre les flashages.
    WiFi.persistent(false);

    // Mise en mode Station pure (client Wi-Fi)
    WiFi.mode(WIFI_STA);

    // Reconnexion automatique si le hotspot redémarre ou si la connexion est perdue
    // APRÈS un premier succès. Ne dispense pas des tentatives explicites
    // ci-dessous pour le tout premier établissement de la connexion.
    WiFi.setAutoReconnect(true);

    // v1.8 : désactive l'économie d'énergie Wi-Fi (modem sleep). Elle peut
    // faire manquer des trames du point d'accès et rendre la connexion
    // difficile ; la consommation supplémentaire est sans importance ici.
    WiFi.setSleep(false);

    // NOTE v1.4 : le scan Wi-Fi diagnostique a été supprimé car il laisse
    // le SDK ESP32 (framework 3.x) dans un état où WiFi.begin() est ignoré
    // (WiFi.status() reste bloqué à 6=DISCONNECTED pendant toute la tentative).

    for (uint8_t attempt = 1; attempt <= WIFI_CONNECT_MAX_ATTEMPTS; attempt++) {
        Serial.print  (F("  --- Tentative "));
        Serial.print  (attempt);
        Serial.print  (F("/"));
        Serial.print  (WIFI_CONNECT_MAX_ATTEMPTS);
        Serial.println(F(" ---"));

        // v1.8 : à partir de la 2e tentative seulement, interrompt la
        // tentative précédente SANS éteindre la radio (wifioff = false) et
        // sans effacer la configuration (eraseap = false). En v1.7,
        // WiFi.disconnect(true, true) éteignait la radio : WiFi.begin(),
        // appelé 100 ms plus tard, était alors ignoré par le SDK quand le
        // point d'accès était déjà actif au démarrage de l'ESP32.
        if (attempt > 1) {
            WiFi.disconnect(false, false);
            delay(500);
        }

        // Lancement de la connexion avec les identifiants définis dans config.h
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

        if (waitForWifiConnection(WIFI_CONNECT_TIMEOUT_MS)) {
            // --- Connexion établie ---
            Serial.println(F("  [OK] Connexion Wi-Fi etablie !"));
            Serial.print  (F("  Tentative reussie : "));
            Serial.print  (attempt);
            Serial.print  (F("/"));
            Serial.println(WIFI_CONNECT_MAX_ATTEMPTS);
            Serial.print  (F("  IP obtenue   : "));
            Serial.println(WiFi.localIP());
            Serial.print  (F("  Passerelle   : "));
            Serial.println(WiFi.gatewayIP());
            Serial.print  (F("  RSSI (signal): "));
            Serial.print  (WiFi.RSSI());
            Serial.println(F(" dBm"));
            printSeparator();
            return true;
        }

        // --- Échec de cette tentative ---
        Serial.print  (F("  [ECHEC] Tentative "));
        Serial.print  (attempt);
        Serial.print  (F("/"));
        Serial.print  (WIFI_CONNECT_MAX_ATTEMPTS);
        Serial.println(F(" : delai depasse sans connexion (WL_CONNECTED non atteint)."));

        if (attempt < WIFI_CONNECT_MAX_ATTEMPTS) {
            Serial.print  (F("  Nouvelle tentative dans "));
            Serial.print  (WIFI_RETRY_DELAY_MS / 1000);
            Serial.println(F(" s..."));
            delay(WIFI_RETRY_DELAY_MS);
        }
    }

    // --- Toutes les tentatives ont échoué : message d'abandon explicite ---
    printSeparator();
    Serial.println(F("  [ABANDON] Wi-Fi indisponible apres toutes les tentatives."));
    Serial.println(F("  Verifiez :"));
    Serial.println(F("    - Le hotspot Wi-Fi du Pi 5 (RPI-HOTSPOT) est-il actif ?"));
    Serial.println(F("    - WIFI_SSID / WIFI_PASSWORD (config.h) sont-ils corrects ?"));
    Serial.println(F("    - L'ESP32 est-il a portee radio du hotspot ?"));
    Serial.println(F("  Le systeme continue en mode degrade :"));
    Serial.println(F("    - Capteur DS18B20 et serveur HTTP demarrent quand meme"));
    Serial.println(F("    - Une nouvelle tentative de connexion aura lieu en tache"));
    Serial.print  (F("      de fond toutes les "));
    Serial.print  (WIFI_BACKGROUND_RETRY_MS / 1000);
    Serial.println(F(" s (voir loop())."));
    printDoubleSeparator();
    return false;
}

// =============================================================================
// INITIALISATION mDNS
// =============================================================================

/**
 * @brief Active le service mDNS sur l'ESP32.
 *
 * Permet l'accès à l'ESP32 via http://thermo.local depuis le Raspberry Pi 5,
 * sans avoir à connaître l'adresse IP attribuée par DHCP.
 *
 * Nécessite que avahi-daemon soit actif sur le Pi 5.
 *
 * @note Doit être appelée APRÈS la connexion Wi-Fi.
 */
static void initMdns() {
    printSeparator();
    Serial.print(F("  mDNS : initialisation pour '"));
    Serial.print(MDNS_HOSTNAME);
    Serial.println(F(".local'..."));

    if (MDNS.begin(MDNS_HOSTNAME)) {
        Serial.print  (F("  [OK] mDNS actif : http://"));
        Serial.print  (MDNS_HOSTNAME);
        Serial.println(F(".local"));
    } else {
        Serial.println(F("  [WARN] Echec mDNS - acces par IP uniquement."));
        Serial.println(F("  Verifiez que avahi-daemon est actif sur le Pi 5."));
    }
}

// =============================================================================
// LECTURE DU CAPTEUR (utilisée dans les handlers HTTP)
// =============================================================================

/**
 * @brief Effectue une lecture de température sur le capteur DS18B20.
 *
 * Met à jour la variable globale currentTemp.
 * En cas d'erreur capteur (DEVICE_DISCONNECTED_C), currentTemp prend
 * la valeur SENSOR_ERROR_VALUE (-999.0).
 *
 * @note Cette fonction est appelée à chaque requête HTTP pour avoir
 *       une mesure fraîche. Pour un usage haute fréquence, envisager
 *       un mécanisme de cache avec horodatage.
 */
static void readSensor() {
    // Demande de conversion de température à tous les capteurs du bus
    sensors.requestTemperatures();

    // Lecture de la température du premier capteur (index 0)
    float tempC = sensors.getTempCByIndex(0);

    // Vérification de la valeur : DEVICE_DISCONNECTED_C (-127.0) = erreur
    if (tempC != DEVICE_DISCONNECTED_C) {
        currentTemp = tempC;
    } else {
        currentTemp = SENSOR_ERROR_VALUE;   // Code d'erreur interne : -999.0
    }
}

// =============================================================================
// DÉCLARATIONS ANTICIPÉES (forward declarations)
// Nécessaires pour les fonctions appelées avant leur définition
// =============================================================================

void printStartupBanner();

// =============================================================================
// GESTIONNAIRES DE ROUTES HTTP
// =============================================================================

/**
 * @brief Gestionnaire HTTP pour GET /api
 *
 * Route destinée au script Python sur le Raspberry Pi 5.
 * Renvoie uniquement la valeur numérique de température en texte brut,
 * avec 1 décimale (ex : "22.5" ou "-999.0" si erreur capteur).
 *
 * Exemple d'appel :
 *   curl http://thermo.local/api
 *   → 22.5
 */
void handleAPI() {
    readSensor();   // Mesure fraîche à chaque requête API

    // Réponse texte brut : valeur seule, sans unité ni HTML
    // Format attendu par le script Python : float parseable directement
    server.send(200, "text/plain", String(currentTemp, 1));
}

/**
 * @brief Gestionnaire HTTP pour GET /
 *
 * Route destinée à un navigateur web (téléphone, PC).
 * Génère une page HTML complète avec :
 *   - Badges d'état capteur et Wi-Fi
 *   - Affichage grand format de la température
 *   - Tableau des informations réseau (SSID, IP)
 *   - Actualisation automatique toutes les 5 secondes
 *
 * Design "card" centré, responsive (compatible mobile).
 */
void handleWebInterface() {
    readSensor();   // Mesure fraîche à chaque affichage

    // --- Préparation des chaînes d'affichage selon l'état du capteur ---
    String tempStr;
    String sensorStatusColor;
    String sensorStatusText;

    if (currentTemp == SENSOR_ERROR_VALUE) {
        // Erreur capteur : affichage tiret + badge rouge
        tempStr           = "--.-";
        sensorStatusColor = "#e74c3c";      // Rouge
        sensorStatusText  = "Erreur Capteur";
    } else {
        // Capteur OK : valeur avec 1 décimale + badge vert
        tempStr           = String(currentTemp, 1);
        sensorStatusColor = "#2ecc71";      // Vert
        sensorStatusText  = "Capteur OK";
    }

    // SSID du réseau actuellement connecté (affiché dans le tableau de bord)
    String wifiSSID = WiFi.SSID();

    // --- Construction de la page HTML ---
    // Design "card" centré, actualisation auto toutes les 5 secondes
    String html;
    html.reserve(2048);   // Pré-allocation pour éviter les réallocations

    html  = F("<!DOCTYPE html><html lang='fr'><head>");
    html += F("<meta charset='UTF-8'>");
    html += F("<meta name='viewport' content='width=device-width, initial-scale=1.0'>");
    html += F("<meta http-equiv='refresh' content='5'>");   // Actualisation auto 5s
    html += F("<title>Thermometre Wi-Fi</title>");
    html += F("<style>");
    html += F("body{font-family:'Segoe UI',sans-serif;background:#f0f2f5;display:flex;");
    html += F("justify-content:center;align-items:center;height:100vh;margin:0;color:#333;}");
    html += F(".card{background:#fff;padding:2rem;border-radius:15px;");
    html += F("box-shadow:0 4px 15px rgba(0,0,0,.1);text-align:center;width:320px;}");
    html += F("h1{color:#2c3e50;font-size:1.4rem;margin-bottom:1rem;");
    html += F("text-transform:uppercase;letter-spacing:1px;}");
    html += F(".temp-container{margin:1.5rem 0;}");
    html += F(".temp{font-size:4.5rem;font-weight:700;color:#2c3e50;margin:0;line-height:1;}");
    html += F(".unit{font-size:1.5rem;vertical-align:super;color:#7f8c8d;}");
    html += F(".badges{display:flex;justify-content:center;gap:10px;margin-bottom:1rem;}");
    html += F(".badge{padding:5px 12px;border-radius:20px;color:#fff;font-size:.75rem;");
    html += F("font-weight:700;text-transform:uppercase;}");
    html += F(".info-grid{display:grid;grid-template-columns:1fr 1fr;gap:10px;");
    html += F("text-align:left;font-size:.85rem;background:#f8f9fa;padding:15px;");
    html += F("border-radius:10px;margin-top:1rem;}");
    html += F(".info-label{color:#95a5a6;font-weight:600;}");
    html += F(".info-value{color:#34495e;font-weight:700;text-align:right;}");
    html += F(".footer{margin-top:1.5rem;font-size:.75rem;color:#bdc3c7;}");
    html += F("</style></head><body>");
    html += F("<div class='card'>");
    html += F("<h1>Machine a Lire</h1>");

    // Badges d'état (capteur + Wi-Fi)
    html += F("<div class='badges'>");
    html += "<div class='badge' style='background-color:" + sensorStatusColor + "'>" + sensorStatusText + "</div>";
    html += F("<div class='badge' style='background-color:#3498db'>WiFi: Connecte</div>");
    html += F("</div>");

    // Affichage de la température
    html += F("<div class='temp-container'>");
    html += "<div class='temp'>" + tempStr + "<span class='unit'>&deg;C</span></div>";
    html += F("</div>");

    // Tableau d'informations réseau
    html += F("<div class='info-grid'>");
    html += "<div class='info-label'>Reseau</div><div class='info-value'>" + wifiSSID + "</div>";
    html += "<div class='info-label'>IP</div><div class='info-value'>" + WiFi.localIP().toString() + "</div>";
    html += F("</div>");

    html += F("<div class='footer'>Projet My Human Kit &bull; IMT 2025</div>");
    html += F("</div></body></html>");

    server.send(200, "text/html", html);
}

// =============================================================================
// SETUP : exécuté une seule fois au démarrage de l'ESP32
// =============================================================================

/**
 * @brief Initialisation complète du système.
 *
 * Ordre d'initialisation :
 *   1. Liaison série (débogage)
 *   2. Affichage de la bannière de démarrage
 *   3. Affichage des paramètres réseau (SSID, mot de passe, mDNS)
 *   4. Test et première mesure du capteur DS18B20
 *   5. Connexion au hotspot Wi-Fi du Pi 5
 *   6. Activation du service mDNS (thermo.local)
 *   7. Enregistrement des routes HTTP (/api et /)
 *   8. Démarrage du serveur HTTP
 *   9. Affichage des URLs d'accès
 */
void setup() {
    // --- 1. Initialisation de la liaison série ---
    Serial.begin(SERIAL_BAUD_RATE);
    delay(1000);   // Délai pour laisser le moniteur série se connecter

    // Affichage immédiat de l'adresse MAC pour identifier la carte physique.
    // Comparez cette adresse avec celle vue dans les logs hostapd du Pi 5
    // (commande : sudo journalctl -u hostapd | grep "STA ")
    // Si les adresses diffèrent, vous ne flashez pas la bonne carte ESP32.
    Serial.println();
    Serial.print(F(">>> MAC Address : "));
    Serial.println(WiFi.macAddress());

    // --- 2. Bannière de démarrage ---
    Serial.println();
    printDoubleSeparator();
    Serial.println(F("  THERMOWIFI 2026.4.2 - Read For Me"));
    Serial.println(F("  (d'apres le projet My Human Kit - IMT 2025)"));
    Serial.println(F("  ESP32 WROOM-32D + Capteur DS18B20"));
    printDoubleSeparator();
    Serial.println();

    // --- 3. Affichage des paramètres réseau ---
    // Permet de vérifier en un coup d'oeil que SSID et mot de passe
    // correspondent à la configuration du hotspot Pi 5
    printNetworkConfig();

    // --- 4. Test du capteur DS18B20 + première mesure ---
    // Exécuté AVANT la connexion Wi-Fi pour diagnostiquer
    // les problèmes capteur indépendamment du réseau
    initAndTestSensor();

    // --- 5. Connexion au hotspot Wi-Fi du Raspberry Pi 5 ---
    // v1.7 : connectWifi() retourne désormais un booléen (au lieu de bloquer
    // indéfiniment) après un nombre fini de tentatives. wifiConnectedOnce
    // est mis à jour ici pour rester cohérent avec la logique de loop().
    // 2026.4.1 : affichage de la raison de chaque déconnexion Wi-Fi
    // (diagnostic uniquement, voir onWifiStaDisconnected()). Enregistré
    // AVANT connectWifi() pour voir aussi les échecs des premières tentatives.
    WiFi.onEvent(onWifiStaDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

    bool wifiOk = connectWifi();
    wifiConnectedOnce         = wifiOk;
    wifiNeedsBackgroundRetry  = !wifiOk;
    lastBackgroundRetryMs     = millis();

    // --- 6. Service mDNS (http://thermo.local) ---
    // Uniquement si la connexion Wi-Fi est établie
    if (wifiOk) {
        initMdns();
    } else {
        Serial.println(F("  [WARN] mDNS non initialise (pas de connexion Wi-Fi au demarrage)."));
        Serial.println(F("  [WARN] mDNS sera active automatiquement des que la reconnexion"));
        Serial.println(F("         en tache de fond (loop()) aboutira."));
    }

    // --- 7. Enregistrement des routes HTTP ---
    server.on("/api", handleAPI);           // Pour le script Python du Pi 5
    server.on("/",    handleWebInterface);  // Pour le navigateur (humain)

    // --- 8. Démarrage du serveur HTTP ---
    server.begin();

    // --- 9. Récapitulatif des URLs d'accès ---
    printStartupBanner();
}

/**
 * @brief Affiche le récapitulatif des URLs d'accès après démarrage complet.
 *
 * Appelée à la fin de setup() pour afficher clairement comment
 * accéder à l'ESP32 depuis le Raspberry Pi 5.
 */
void printStartupBanner() {
    printDoubleSeparator();
    Serial.println(F("  SERVEUR HTTP DEMARRE"));
    printDoubleSeparator();
    Serial.print  (F("  Interface Web : http://"));
    Serial.print  (MDNS_HOSTNAME);
    Serial.println(F(".local/"));
    Serial.print  (F("  API Python    : http://"));
    Serial.print  (MDNS_HOSTNAME);
    Serial.println(F(".local/api"));
    if (WiFi.status() == WL_CONNECTED) {
        Serial.print  (F("  Via IP directe: http://"));
        Serial.print  (WiFi.localIP());
        Serial.println(F("/api"));
    }
    Serial.println(F("  Capteur DS18B20 : pret"));
    printDoubleSeparator();
    Serial.println();
}

/**
 * @brief Relance une tentative de connexion Wi-Fi en tâche de fond, sans bloquer.
 *
 * v1.7 - Appelée depuis loop() uniquement lorsque les tentatives initiales
 * de connectWifi() (dans setup()) ont toutes échoué (wifiNeedsBackgroundRetry
 * == true) et que le Wi-Fi est toujours déconnecté. Contrairement à
 * connectWifi(), cette fonction ne bloque JAMAIS loop() : elle relance
 * WiFi.begin() une seule fois puis rend immédiatement la main. Le succès
 * éventuel sera détecté au(x) passage(s) suivant(s) de loop() par la
 * surveillance habituelle de WiFi.status().
 *
 * 2026.4.2 - Tentative simple, sans aucune condition. Si le point d'accès
 * du Pi 5 garde une association « fantôme » pour notre adresse MAC, ces
 * tentatives échouent jusqu'à ce que hotspot-watchdog.service (côté Pi)
 * supprime l'entrée ; la tentative suivante réussit alors. Voir
 * l'historique 2026.4.1 / 2026.4.2 en tête de fichier.
 *
 * @note Respecte l'espacement WIFI_BACKGROUND_RETRY_MS (config.h) entre
 *       deux tentatives, pour ne pas saturer le SDK Wi-Fi d'appels répétés.
 *       Met à jour lastBackgroundRetryMs pour ce faire.
 */
static void attemptBackgroundWifiReconnect() {
    lastBackgroundRetryMs = millis();

    Serial.println(F("\n[WIFI] Tentative de reconnexion en tache de fond..."));
    // v1.8 : la radio reste allumée (voir connectWifi()).
    WiFi.disconnect(false, false);
    delay(500);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

// =============================================================================
// LOOP : boucle principale, exécutée en continu après setup()
// =============================================================================

/**
 * @brief Boucle principale de traitement.
 *
 * - Délègue le traitement des requêtes HTTP entrantes au serveur.
 * - Surveille l'état de la connexion Wi-Fi en permanence.
 * - Initialise mDNS dès que la connexion Wi-Fi est établie, même si
 *   celle-ci arrive APRÈS les tentatives de setup() (cas fréquent quand
 *   l'ESP32 démarre plus vite que le hotspot du Pi 5).
 * - Arrête proprement mDNS en cas de déconnexion pour éviter les
 *   conflits lors de la reconnexion automatique suivante.
 * - v1.7 : si les WIFI_CONNECT_MAX_ATTEMPTS tentatives de setup() ont
 *   toutes échoué, retente une connexion en tâche de fond toutes les
 *   WIFI_BACKGROUND_RETRY_MS millisecondes, sans jamais bloquer le
 *   traitement des requêtes HTTP.
 *
 * @note WiFi.setAutoReconnect(true) gère la reconnexion bas niveau après
 *       une PREMIÈRE connexion réussie. Cette boucle détecte le changement
 *       d'état, initialise les services applicatifs (mDNS) qui en
 *       dépendent, et gère en plus le cas où aucune connexion n'a jamais
 *       pu être établie du tout (voir attemptBackgroundWifiReconnect()).
 */
void loop() {
    // Traitement des requêtes HTTP entrantes.
    // Doit être appelé aussi souvent que possible pour rester réactif.
    server.handleClient();

    // Surveillance de l'état de la connexion Wi-Fi
    if (WiFi.status() == WL_CONNECTED) {

        if (!wifiConnectedOnce) {
            // --- Première connexion ou reconnexion détectée ---
            // Ce bloc est exécuté une seule fois par session de connexion,
            // que la connexion ait réussi dans setup() ou plus tard via
            // la reconnexion automatique de WiFi.setAutoReconnect(true).

            Serial.println(F("\n[WIFI] Connexion (re)etablie !"));
            Serial.print  (F("[WIFI] IP obtenue  : "));
            Serial.println(WiFi.localIP());
            Serial.print  (F("[WIFI] Passerelle  : "));
            Serial.println(WiFi.gatewayIP());
            Serial.print  (F("[WIFI] RSSI signal : "));
            Serial.print  (WiFi.RSSI());
            Serial.println(F(" dBm"));

            // Initialisation (ou réinitialisation) du service mDNS.
            // Nécessaire ici car si le timeout de setup() a expiré avant
            // la connexion Wi-Fi, initMdns() n'a pas été appelé dans setup().
            if (MDNS.begin(MDNS_HOSTNAME)) {
                Serial.print  (F("[WIFI] mDNS actif  : http://"));
                Serial.print  (MDNS_HOSTNAME);
                Serial.println(F(".local"));
                Serial.print  (F("[WIFI] API Python  : http://"));
                Serial.print  (MDNS_HOSTNAME);
                Serial.println(F(".local/api"));
            } else {
                Serial.println(F("[WIFI] [WARN] mDNS echec - acces par IP uniquement."));
                Serial.print  (F("[WIFI] API Python  : http://"));
                Serial.print  (WiFi.localIP());
                Serial.println(F("/api"));
            }

            wifiConnectedOnce        = true;    // Ne pas répéter ce bloc jusqu'à déconnexion
            wifiNeedsBackgroundRetry = false;   // v1.7 - connexion obtenue : plus besoin de retenter
            lastDisconnectReason     = 0;       // 2026.4.2 - la prochaine panne sera affichée en entier
        }

    } else {
        // Wi-Fi déconnecté
        if (wifiConnectedOnce) {
            // Transition connecté → déconnecté : arrêt propre de mDNS
            Serial.println(F("\n[WIFI] Connexion perdue !"));
            Serial.println(F("[WIFI] Reconnexion automatique en cours..."));
            MDNS.end();             // Libère les ressources mDNS proprement
            wifiConnectedOnce = false;  // Permettre la réinitialisation au retour
        }

        // v1.7 - Reconnexion en tâche de fond : uniquement si les tentatives
        // initiales de setup() ont toutes échoué (wifiNeedsBackgroundRetry).
        // Ne bloque jamais loop() : une seule tentative WiFi.begin() est
        // relancée par intervalle WIFI_BACKGROUND_RETRY_MS ; le succès
        // éventuel sera détecté au prochain passage dans le bloc ci-dessus.
        if (wifiNeedsBackgroundRetry &&
            (millis() - lastBackgroundRetryMs >= WIFI_BACKGROUND_RETRY_MS)) {
            attemptBackgroundWifiReconnect();
        }
    }

    // Petite pause pour ne pas saturer le CPU (définie dans config.h)
    delay(LOOP_DELAY_MS);
}
