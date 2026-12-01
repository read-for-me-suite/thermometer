// =============================================================================
// Module      : config.h
// Description : Fichier de configuration central du projet ThermoWifi.
//               Regroupe toutes les constantes modifiables par l'utilisateur :
//               - Paramètres réseau Wi-Fi (SSID, mot de passe)
//               - Paramètres matériels (broche GPIO du DS18B20)
//               - Paramètres du serveur HTTP (port)
//               - Paramètres du capteur (valeur d'erreur, délais)
//               - Paramètres mDNS (nom de l'ESP32 sur le réseau)
//
//               Ce fichier est le SEUL à modifier pour adapter le projet
//               à un autre réseau ou à une autre carte.
//
// Projet      : Read For Me - machine à lire multifonction open source
// Origine     : projet initial My Human Kit - IMT 2025 (ThermoWifi_MHK)
// =============================================================================
// __version__ = "2026.4.2"
// Modification 2026.4.2 : suppression de WIFI_ASSOC_NO_IP_MAX_CHECKS (logique
//   abandonnée, le déblocage est fait côté Pi par hotspot-watchdog.service) ;
//   ajout de WIFI_REASON_REPEAT_LOG_EVERY (anti-répétition des messages).
// __date__    = "2026-12-01"
// Modification 2026.4.1 : ajout de WIFI_ASSOC_NO_IP_MAX_CHECKS (nombre de
//   contrôles de fond « associé sans adresse IP » avant désauthentification
//   explicite ; voir l'historique 2026.4.1 de main.cpp).
// Modification v1.8 : aucun réglage modifié (corrections dans main.cpp)
// Modification v1.7 : ajout des reglages de connexion Wi-Fi par tentatives
//   (WIFI_CONNECT_MAX_ATTEMPTS, WIFI_RETRY_DELAY_MS, WIFI_BACKGROUND_RETRY_MS)
//   pour remplacer l'attente indefinie de v1.6 par un nombre fini d'essais
//   avec timeout, suivi d'un message de resultat clair (connecte / abandon).
// =============================================================================

#pragma once   // Garde d'inclusion (équivalent de #ifndef/#define/#endif)

// =============================================================================
// CONFIGURATION RÉSEAU WI-FI
// IMPORTANT : ces deux valeurs doivent correspondre exactement à celles
// définies dans le script PI_5_Wifi_Hot_Spot_configuration.sh :
//   - variable SSID       → WIFI_SSID
//   - variable PASSPHRASE → WIFI_PASSWORD
// =============================================================================

/// SSID du réseau Wi-Fi auquel l'ESP32 doit se connecter (hotspot Pi 5)
#define WIFI_SSID       "RPI-HOTSPOT"

/// Mot de passe WPA2 du réseau (doit correspondre à PASSPHRASE= dans le script bash)
#define WIFI_PASSWORD   "Test12345678"

// =============================================================================
// CONFIGURATION mDNS
// L'ESP32 sera joignable via http://<MDNS_HOSTNAME>.local
// Nécessite avahi-daemon actif sur le Raspberry Pi 5
// =============================================================================

/// Nom mDNS de l'ESP32 → accessible via http://thermo.local
#define MDNS_HOSTNAME   "thermo"

// =============================================================================
// CONFIGURATION MATÉRIELLE
// =============================================================================

/// Broche GPIO du bus OneWire pour le capteur DS18B20
/// Câblage : DS18B20 DATA → GPIO 4, avec résistance pull-up 4.7kΩ vers 3.3V
#define ONE_WIRE_BUS_PIN  4

// =============================================================================
// CONFIGURATION DU SERVEUR HTTP
// =============================================================================

/// Port d'écoute du serveur HTTP (80 = port standard HTTP)
#define HTTP_SERVER_PORT  80

// =============================================================================
// CONFIGURATION DU CAPTEUR DS18B20
// =============================================================================

/// Valeur retournée par DallasTemperature en cas d'erreur capteur
/// (DEVICE_DISCONNECTED_C = -127.0°C)
#define SENSOR_ERROR_VALUE   -999.0f

/// Nombre maximal de tentatives de connexion Wi-Fi au démarrage (setup()).
/// v1.7 : remplace l'attente indéfinie de v1.6. Après ce nombre d'essais
/// infructueux, l'ESP32 abandonne, affiche un message clair et poursuit
/// son démarrage en mode dégradé (capteur + serveur HTTP actifs, mais
/// injoignables tant que le Wi-Fi n'est pas rétabli en tâche de fond).
#define WIFI_CONNECT_MAX_ATTEMPTS   3

/// Délai d'attente maximum PAR tentative de connexion Wi-Fi (ms).
/// v1.6 avait constaté que le SDK ESP32 peut mettre jusqu'à 15-20s pour
/// traiter le DHCP ACK après l'association WPA2 : ce délai est donc fixé
/// suffisamment large pour laisser cette marge à chaque tentative.
#define WIFI_CONNECT_TIMEOUT_MS   15000

/// Délai de pause entre deux tentatives de connexion Wi-Fi (ms).
/// Laisse le temps au module Wi-Fi de se réinitialiser proprement et,
/// le cas échéant, au hotspot du Pi 5 de finir son propre démarrage.
#define WIFI_RETRY_DELAY_MS   2000

/// Période de nouvelle tentative en tâche de fond, dans loop() (ms).
/// Utilisée uniquement si les WIFI_CONNECT_MAX_ATTEMPTS tentatives de
/// setup() ont toutes échoué : l'ESP32 retente alors périodiquement une
/// connexion sans jamais bloquer loop() ni le serveur HTTP.
#define WIFI_BACKGROUND_RETRY_MS   30000

/// 2026.4.2 - Anti-répétition des messages de déconnexion Wi-Fi.
/// Le SDK signale une déconnexion à chaque essai raté (plusieurs par
/// seconde quand le point d'accès ne répond pas). Une même raison n'est
/// affichée qu'à son premier passage, puis une fois toutes les
/// WIFI_REASON_REPEAT_LOG_EVERY répétitions, avec leur nombre.
/// Valeur 20 : environ un rappel toutes les 20 à 40 s dans le cas observé
/// le 01/12/2026 (AUTH_EXPIRE à répétition).
#define WIFI_REASON_REPEAT_LOG_EVERY   20

/// Délai de la boucle principale pour ne pas saturer le CPU (ms)
#define LOOP_DELAY_MS   5

// =============================================================================
// CONFIGURATION DE LA SORTIE SÉRIE (débogage)
// =============================================================================

/// Vitesse de la liaison série (doit correspondre à monitor_speed dans platformio.ini)
#define SERIAL_BAUD_RATE  115200
