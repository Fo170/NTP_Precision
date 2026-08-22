#include <Arduino.h>

// Inclusions spécifiques ESP8266 (échafaudage non utilisé par la démo)
#if defined(ARDUINO_ARCH_ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
  #include <WiFiClient.h>
  #include <ESP8266mDNS.h>
  #include <ESP8266HTTPUpdateServer.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#ifndef LED_BUILTIN
  #define LED_BUILTIN  2
#endif

#include "connexions.h"
const char* ssid = __ssid__;
const char* password = __password__;

#include <NTP_Precision.h>

// Client NTP de précision (serveur par défaut : time.google.com)
NTP_Precision ntp;

// Exemple : Tester et afficher les informations de plusieurs serveurs
void testMultipleNTPServers() {
  const char* servers[] = {
    NTPServers::GOOGLE_1,
    NTPServers::CLOUDFLARE,
    NTPServers::POOL_FRANCE,
    NTPServers::OBSPM_PRIMARY
  };

  Serial.println("\n═══════════════════════════════════════════════════════════");
  Serial.println("🧪 TEST DE PLUSIEURS SERVEURS NTP");
  Serial.println("═══════════════════════════════════════════════════════════\n");

  for (int i = 0; i < 4; i++) {
    Serial.print("Test du serveur : ");
    Serial.println(servers[i]);

    byte ip[4];
    if (ntp.resolveHost(servers[i], ip)) {
      NTPTime result = ntp.sync(ip, 4);

      if (result.valid) {
        Serial.print("✅ Timestamp : ");
        Serial.println(String(result.timestamp, 3));
        Serial.print("⏱️  RTT : ");
        Serial.print(result.roundTripMs);
        Serial.println(" ms");
      } else {
        Serial.println("❌ Pas de réponse NTP");
      }
    }
    Serial.println();
    delay(1000);
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);

  Serial.println("\n\n====================================");
  Serial.println("ESP8266 - NTP Precision Time Demo");
  Serial.println("====================================\n");

  // Connexion WiFi
  Serial.print("📶 Connexion WiFi à ");
  Serial.print(ssid);
  Serial.print(" ");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int tentatives = 0;
  while (WiFi.status() != WL_CONNECTED && tentatives < 30) {
    delay(500);
    Serial.print(".");
    tentatives++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("✅ WiFi connecté");
    Serial.print("🔗 IP : ");
    Serial.println(WiFi.localIP());
    Serial.print("📶 RSSI : ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm\n");
  } else {
    Serial.println("❌ Échec connexion WiFi");
    Serial.println("🔄 Redémarrage dans 10s...");
    delay(10000);
    ESP.restart();
  }

  testMultipleNTPServers();
}

void loop() {
  Serial.println("═══════════════════════════════════════════════════════════");
  Serial.println("⏰ SYNCHRONISATION NTP");
  Serial.println("═══════════════════════════════════════════════════════════");

  // ========== MÉTHODE 1 : Serveur par défaut du client ==========
  Serial.println("\n--- Méthode 1 : Serveur par défaut ---");
  NTPTime ntpTime = ntp.sync();

  // ========== MÉTHODE 2 : Résolution manuelle puis requête ==========
  // Serial.println("\n--- Méthode 2 : Résolution manuelle ---");
  // byte ntp_ip[4];
  // if (ntp.resolveHost("time.google.com", ntp_ip)) {
  //   NTPTime ntpTime = ntp.sync(ntp_ip, 4);
  // }

  // ========== MÉTHODE 3 : Test de plusieurs serveurs ==========
  // Serial.println("\n--- Méthode 3 : Sélection du meilleur serveur ---");
  // const char* serverList[] = {
  //   NTPServers::GOOGLE_1,
  //   NTPServers::CLOUDFLARE,
  //   NTPServers::POOL_FRANCE
  // };
  // NTPTime ntpTime = ntp.syncBest(serverList, 3, 4);

  // ========== MÉTHODE 4 : Fonctions avancées ==========
  Serial.println("\n--- Méthode 4 : Fonctions avancées ---");

  // Résolution DNS vers IPAddress (overload)
  IPAddress dnsIP;
  if (ntp.resolveHost(NTPServers::CLOUDFLARE, dnsIP)) {
    Serial.print("  DNS (IPAddress)   : ");
    Serial.println(dnsIP.toString());
  }

  // NTPTime::format() : formatage compact de la mesure
  NTPTime fmtTime = ntp.sync();
  if (fmtTime.valid) {
    Serial.print("  NTPTime.format()  : ");
    Serial.println(fmtTime.format());
    Serial.print("  lastRTT()         : ");
    Serial.print(ntp.lastRTT());
    Serial.println(" ms");
  }

  // getUnixSeconds() : secondes Unix brutes
  unsigned long unixtime = ntp.getUnixSeconds();
  if (unixtime > 0) {
    Serial.print("  getUnixSeconds()  : ");
    Serial.println(unixtime);
  }

  // Horloge synthétique interne + métriques de stabilité
  Serial.print("  getNowEpoch()     : ");
  Serial.println(String(ntp.getNowEpoch(), 3));
  Serial.print("  getLastOffset()   : ");
  Serial.print(String(ntp.getLastOffset() * 1000.0, 3));
  Serial.println(" ms");
  Serial.print("  getJitter()       : ");
  Serial.print(String(ntp.getJitter() * 1000.0, 3));
  Serial.println(" ms");

  // affEpochSvrNTP() : résumé résolution + heure pour un serveur
  Serial.print("  affEpochSvrNTP()  :\n");
  Serial.println(ntp.affEpochSvrNTP(NTPServers::POOL_FRANCE));

  // syncBest() : sélection du serveur avec le plus faible RTT
  const char* bestList[] = {
    NTPServers::GOOGLE_1,
    NTPServers::CLOUDFLARE,
    NTPServers::POOL_FRANCE
  };
  NTPTime best = ntp.syncBest(bestList, 3, 4);
  if (best.valid) {
    Serial.print("  Meilleur timestamp : ");
    Serial.println(String(best.timestamp, 3));
  }

  if (ntpTime.valid) {
    Serial.println("✅ Synchronisation réussie !\n");

    // ========== TIMESTAMP BRUT ==========
    Serial.println("--- Timestamp Unix ---");
    Serial.print("Timestamp complet : ");
    Serial.println(String(ntpTime.timestamp, 3));
    Serial.print("Secondes          : ");
    Serial.println(ntpTime.seconds);
    unsigned long ms = ntpTime.getMilliseconds();
    Serial.print("Millisecondes     : ");
    Serial.println(ms);
    Serial.print("Round-trip time   : ");
    Serial.print(ntpTime.roundTripMs);
    Serial.println(" ms");

    // ========== MÉTRIQUES DE STABILITÉ (RFC 5905) ==========
    Serial.println("--- Métriques de stabilité (RFC 5905) ---");
    Serial.print("Transit (aller)   : ");
    Serial.print(ntpTime.oneWayDelayMs, 3);
    Serial.println(" ms");
    Serial.print("Offset serveur/cl : ");
    Serial.print(ntpTime.getOffsetMs(), 3);
    Serial.println(" ms");
    Serial.print("Jitter (gigue)    : ");
    Serial.print(ntpTime.getJitterMs(), 3);
    Serial.println(" ms\n");

    // ========== HEURE GMT ==========
    Serial.println("--- Heure GMT (Temps Universel) ---");
    DateTime gmtTime = DateTime::fromTimestamp(ntpTime.timestamp);
    Serial.println(gmtTime.format());
    Serial.print("Format ISO 8601   : ");
    Serial.println(gmtTime.formatISO());
    Serial.println();

    // ========== HEURE LOCALE (FRANCE) avec gestion automatique été/hiver ==========
    Serial.println("--- Heure Locale (France) - Automatique été/hiver ---");
    DateTime localTime = LOCAL_TIMEZONE_RULE.toLocal(ntpTime.timestamp);
    Serial.println(localTime.format());
    Serial.print("Format ISO 8601   : ");
    Serial.println(localTime.formatISO());

    // Indiquer si on est en heure d'été ou d'hiver
    if (LOCAL_TIMEZONE_RULE.hasDST) {
      if (LOCAL_TIMEZONE_RULE.isSummerTime(gmtTime)) {
        Serial.println("🌞 Mode : Heure d'été (CEST - GMT+2)");
      } else {
        Serial.println("❄️  Mode : Heure d'hiver (CET - GMT+1)");
      }
    }
    Serial.println();

    // ========== AUTRES FUSEAUX HORAIRES avec gestion automatique ==========
    Serial.println("--- Autres fuseaux horaires (avec DST automatique) ---");

    // New York
    DateTime nyTime = TimezoneRules::US_EASTERN.toLocal(ntpTime.timestamp);
    Serial.print("🗽 New York       : ");
    Serial.print(nyTime.format());
    Serial.print(" (");
    Serial.print(TimezoneRules::US_EASTERN.formatAbbreviation(gmtTime));
    Serial.println(")");

    // Los Angeles
    DateTime laTime = TimezoneRules::US_PACIFIC.toLocal(ntpTime.timestamp);
    Serial.print("🌴 Los Angeles    : ");
    Serial.print(laTime.format());
    Serial.print(" (");
    Serial.print(TimezoneRules::US_PACIFIC.formatAbbreviation(gmtTime));
    Serial.println(")");

    // Londres
    DateTime londonTime = TimezoneRules::EUROPE_LONDON.toLocal(ntpTime.timestamp);
    Serial.print("🇬🇧 Londres        : ");
    Serial.print(londonTime.format());
    Serial.print(" (");
    Serial.print(TimezoneRules::EUROPE_LONDON.formatAbbreviation(gmtTime));
    Serial.println(")");

    // Tokyo (pas de DST)
    DateTime tokyoTime = TimezoneRules::ASIA_TOKYO.toLocal(ntpTime.timestamp);
    Serial.print("🗼 Tokyo          : ");
    Serial.print(tokyoTime.format());
    Serial.println(" (JST - pas de changement)");

    // Sydney
    DateTime sydneyTime = TimezoneRules::AUSTRALIA_SYDNEY.toLocal(ntpTime.timestamp);
    Serial.print("🏖️  Sydney         : ");
    Serial.print(sydneyTime.format());
    Serial.print(" (");
    Serial.print(TimezoneRules::AUSTRALIA_SYDNEY.formatAbbreviation(gmtTime));
    Serial.println(")");

    Serial.println();

    // ========== CONVERSION LOCAL <-> GMT ==========
    Serial.println("--- Conversion Local <-> GMT (avec DST) ---");

    // De local vers GMT
    DateTime convertedGMT = localTime.toGMT();
    Serial.print("Local → GMT       : ");
    Serial.println(convertedGMT.format());

    // De GMT vers local (avec DST automatique)
    DateTime convertedLocal = LOCAL_TIMEZONE_RULE.toLocal(gmtTime.toTimestamp());
    Serial.print("GMT → Local       : ");
    Serial.println(convertedLocal.format());

    Serial.println();

    // ========== DÉMONSTRATION DATES DE CHANGEMENT ==========
    Serial.println("--- Vérification des dates de changement 2025 ---");

    // Dernier dimanche de mars 2025 (passage heure d'été)
    int lastSunMarch = DateTime::getLastSunday(2025, 3);
    Serial.print("🌞 Passage heure d'été : ");
    Serial.print(lastSunMarch);
    Serial.println(" mars 2025 à 01h00 UTC (02h00 CET → 03h00 CEST)");

    // Dernier dimanche d'octobre 2025 (passage heure d'hiver)
    int lastSunOct = DateTime::getLastSunday(2025, 10);
    Serial.print("❄️  Passage heure d'hiver : ");
    Serial.print(lastSunOct);
    Serial.println(" octobre 2025 à 01h00 UTC (03h00 CEST → 02h00 CET)");

    Serial.println();

    // Message de debug NTP
    if (ntp.getLastDebugMessage().length() > 0) {
      Serial.println("--- Détails NTP ---");
      Serial.println(ntp.getLastDebugMessage());
    }

  } else {
    Serial.println("❌ Échec de la synchronisation NTP");
    Serial.println("Vérifiez votre connexion réseau et le serveur NTP.");
  }

  Serial.println("═══════════════════════════════════════════════════════════\n");

  // Attente avant la prochaine synchronisation
  Serial.println("⏳ Prochaine synchronisation dans 30 secondes...\n");
  delay(30 * 1000);
}

// FONCTIONS UTILITAIRES OPTIONNELLES
// Vous pouvez appeler ces fonctions depuis n'importe où dans votre code

// Obtenir l'heure GMT actuelle
DateTime getCurrentGMT() {
  NTPTime ntpTime = ntp.sync();
  if (ntpTime.valid) {
    return DateTime::fromTimestamp(ntpTime.timestamp);
  }
  DateTime invalid;
  invalid.year = 0;  // Marqueur d'invalidité
  return invalid;
}

// Obtenir l'heure locale actuelle avec gestion automatique été/hiver
DateTime getCurrentLocal() {
  NTPTime ntpTime = ntp.sync();
  if (ntpTime.valid) {
    return LOCAL_TIMEZONE_RULE.toLocal(ntpTime.timestamp);
  }
  DateTime invalid;
  invalid.year = 0;
  return invalid;
}

// Afficher simplement l'heure avec DST automatique
void printCurrentTime() {
  NTPTime ntpTime = ntp.sync();
  if (ntpTime.valid) {
    DateTime localTime = LOCAL_TIMEZONE_RULE.toLocal(ntpTime.timestamp);
    Serial.print("Heure actuelle : ");
    Serial.print(localTime.format());

    // Indiquer le mode
    DateTime gmtTime = DateTime::fromTimestamp(ntpTime.timestamp);
    if (LOCAL_TIMEZONE_RULE.isSummerTime(gmtTime)) {
      Serial.println(" (Heure d'été)");
    } else {
      Serial.println(" (Heure d'hiver)");
    }
  } else {
    Serial.println("Impossible d'obtenir l'heure");
  }
}
