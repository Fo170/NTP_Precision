#ifndef NTP_PRECISION_H
#define NTP_PRECISION_H

// Version de la librairie (source UNIQUE — agrégée par liste_lib.h)
#define __NTP_PRECISION_H_VERSION__ "1.0.3"

// ============================================================
// Librairie NTP_Precision v1.0.3 (header-only)
// Client NTP de précision (RFC 5905) : timestamps sub-seconde,
// compensation RTT et fuseaux horaires avec gestion été/hiver (DST).
// Auteur : Olivier FOURNET (Fo170) - Licence GPL-3.0-only
// https://github.com/Fo170/NTP_Precision
// Toutes les fonctionnalités sont regroupées dans des classes :
//   - NTPTime        : données d'une mesure NTP + formatage
//   - DateTime       : conversion timestamp <-> date/heure + formatage
//   - TimezoneRule   : règle de fuseau avec DST (par région)
//   - NTP_Precision  : client réseau NTP (UDP, résolution DNS, RTT)
//
// v1.0.1 — validation RFC 5905 §8 des réponses NTP : request() acceptait
// n'importe quel paquet UDP >= 48 o comme réponse NTP valide, sans les
// tests RFC 5905 §8. Une réponse stratum 0 (kiss-o'-death / serveur non
// synchronisé, timestamps à zéro) faisait wrapper sec - 2208988800UL en
// unsigned long (~2,09e9 s) -> offset aberrant ~3e8 s qui empoisonnait le
// filtre de gigue (décroissance 1/16 par sync, ~6-10 h pour s'effacer).
// Correctifs : validation stratum (1..15) + écho d'origine T1 (octets
// 24..31 == 40..47) + bornes de cohérence (|offset| < 1 s, RTT < 1 s) +
// purge _jitter > 1 s en une sync. Une mesure rejetée ne touche NI le
// filtre de gigue NI l'ancre d'horloge synthétique.
// ============================================================

#include <Arduino.h>

// ============================================================
// Abstraction de la couche réseau (portabilité multi-plateforme)
//   - Cores WiFi (ESP8266, ESP32, RP2040/Pico W) :
//         UDP = WiFiUDP, DNS = WiFi.hostByName()
//   - Autres plateformes (AVR + shield Ethernet, ...) :
//         UDP = EthernetUDP, DNS = DNSClient (librairie Ethernet)
// La classe NTP_UDP_CLASS est utilisée par NTP_Precision.
// ============================================================
#if defined(ARDUINO_ARCH_ESP8266)
  #include <ESP8266WiFi.h>
  #define NTP_UDP_CLASS WiFiUDP
#elif defined(ARDUINO_ARCH_ESP32) || defined(ARDUINO_ARCH_RP2040)
  #include <WiFi.h>
  #define NTP_UDP_CLASS WiFiUDP
#else
  #include <Ethernet.h>
  #include <EthernetUdp.h>
  #include <Dns.h>
  #define NTP_UDP_CLASS EthernetUDP
#endif

#define SECS_PER_HOUR 3600
#define NTP_PACKET_SIZE 48

// Tableau des jours de la semaine
const char* daysOfWeek[] = {"Dimanche", "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi"};
const char* monthsOfYear[] = {"", "Janvier", "Février", "Mars", "Avril", "Mai", "Juin",
                               "Juillet", "Août", "Septembre", "Octobre", "Novembre", "Décembre"};

// ============================================================
// Structure pour stocker le temps NTP avec précision
// ============================================================
struct NTPTime {
  unsigned long seconds;      // Secondes depuis 1900
  unsigned long fraction;     // Fraction de seconde (0-4294967295)
  double timestamp;           // Timestamp Unix avec décimales
  unsigned long roundTripMs;  // Temps d'aller-retour en ms
  double offset;              // Écart d'horloge serveur - client (RFC 5905 θ), en s, signé
  double jitter;              // Gigue (RFC 5905 §8) : stabilité du serveur, en s
  double oneWayDelayMs;       // Transit mono-directionnel (RTT précis / 2), en ms
  bool valid;                 // Validité de la mesure

  // Convertit une fraction NTP (32 bits) en millisecondes
  static double fractionToMs(unsigned long fraction) {
    return (fraction / 4294967296.0) * 1000.0;
  }

  // Convertit une fraction NTP en secondes décimales
  static double fractionToSeconds(unsigned long fraction) {
    return fraction / 4294967296.0;
  }

  // Retourne les millisecondes du timestamp Unix
  unsigned long getMilliseconds() const {
    return (unsigned long)((timestamp - (unsigned long)timestamp) * 1000);
  }

  // Retourne l'offset en millisecondes
  double getOffsetMs() const {
    return offset * 1000.0;
  }

  // Retourne la gigue en millisecondes
  double getJitterMs() const {
    return jitter * 1000.0;
  }

  // Formate une mesure NTP en chaîne lisible
  String format() const {
    if (!valid) {
      return "Invalid NTP time";
    }
    String result = "";
    result += "Timestamp: ";
    result += String(timestamp, 3);
    unsigned long ms = getMilliseconds();
    result += " (" + String(seconds) + "s + " + String(ms) + "ms)";
    result += " / RTT: " + String(roundTripMs) + "ms";
    result += " / Offset: " + String(offset * 1000.0, 3) + "ms";
    result += " / Jitter: " + String(jitter * 1000.0, 3) + "ms";
    return result;
  }
};

// ============================================================
// Classe pour stocker et convertir une date/heure complète
// ============================================================
class DateTime {
public:
  int year;
  int month;
  int day;
  int hour;
  int minute;
  int second;
  int millisecond;
  String dayOfWeek;
  float timezoneOffset;  // Décalage horaire en heures (ex: 1.0 pour GMT+1, -5.0 pour GMT-5)

  // Vérifie si une année est bissextile
  static bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
  }

  // Retourne le nombre de jours dans un mois
  static int daysInMonth(int month, int year) {
    const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYear(year)) {
      return 29;
    }
    return days[month];
  }

  // Calcule le jour de la semaine (algorithme de Zeller)
  // 0 = Dimanche
  static int computeDayOfWeek(int year, int month, int day) {
    if (month < 3) {
      month += 12;
      year--;
    }
    int k = year % 100;
    int j = year / 100;
    int h = (day + ((13 * (month + 1)) / 5) + k + (k / 4) + (j / 4) - (2 * j)) % 7;
    return (h + 6) % 7;  // Convertit pour avoir 0=Dimanche
  }

  // Calcule le dernier dimanche d'un mois donné
  static int getLastSunday(int year, int month) {
    int lastDay = daysInMonth(month, year);
    int dow = computeDayOfWeek(year, month, lastDay);
    int daysBack = dow;
    return lastDay - daysBack;
  }

  // Convertit un timestamp Unix en date/heure (avec décalage optionnel)
  static DateTime fromTimestamp(double timestamp, float timezoneOffset = 0.0) {
    DateTime dt;
    dt.timezoneOffset = timezoneOffset;

    // Ajouter le décalage horaire
    timestamp += timezoneOffset * 3600.0;

    unsigned long seconds = (unsigned long)timestamp;
    dt.millisecond = (int)((timestamp - seconds) * 1000);

    // Calcul de l'heure, minute, seconde
    dt.second = seconds % 60;
    seconds /= 60;
    dt.minute = seconds % 60;
    seconds /= 60;
    dt.hour = seconds % 24;
    unsigned long days = seconds / 24;

    // Calcul de la date (depuis 1970-01-01)
    dt.year = 1970;
    while (true) {
      unsigned long daysInYear = isLeapYear(dt.year) ? 366 : 365;
      if (days >= daysInYear) {
        days -= daysInYear;
        dt.year++;
      } else {
        break;
      }
    }

    // Calcul du mois et du jour
    dt.month = 1;
    while (dt.month <= 12) {
      unsigned long daysInCurrentMonth = daysInMonth(dt.month, dt.year);
      if (days >= daysInCurrentMonth) {
        days -= daysInCurrentMonth;
        dt.month++;
      } else {
        break;
      }
    }
    dt.day = days + 1;

    // Calcul du jour de la semaine
    int dow = computeDayOfWeek(dt.year, dt.month, dt.day);
    dt.dayOfWeek = String(daysOfWeek[dow]);

    return dt;
  }

  // Convertit cette DateTime en timestamp Unix (GMT)
  double toTimestamp() const {
    // Nombre de jours depuis 1970-01-01
    long days = 0;

    // Ajouter les années complètes
    for (int y = 1970; y < year; y++) {
      days += isLeapYear(y) ? 366 : 365;
    }

    // Ajouter les mois complets de l'année en cours
    for (int m = 1; m < month; m++) {
      days += daysInMonth(m, year);
    }

    // Ajouter les jours
    days += day - 1;

    // Calculer le timestamp
    double timestamp = days * 86400.0 + hour * 3600.0 + minute * 60.0 + second + millisecond / 1000.0;

    // Soustraire le décalage horaire pour revenir en GMT
    timestamp -= timezoneOffset * 3600.0;

    return timestamp;
  }

  // Convertit cette heure locale en GMT
  DateTime toGMT() const {
    double timestamp = toTimestamp();
    return fromTimestamp(timestamp, 0.0);
  }

  // Convertit cette heure GMT en heure locale (décalage fixe)
  DateTime toLocal(float timezoneOffset) const {
    double timestamp = toTimestamp();
    return fromTimestamp(timestamp, timezoneOffset);
  }

  // Formate cette DateTime en chaîne lisible
  String format(bool showTimezone = true) const {
    String result = "";

    // Jour de la semaine et date
    result += dayOfWeek + " ";
    result += String(day) + " ";
    result += String(monthsOfYear[month]) + " ";
    result += String(year);

    // Heure
    result += " - ";
    if (hour < 10) result += "0";
    result += String(hour) + ":";
    if (minute < 10) result += "0";
    result += String(minute) + ":";
    if (second < 10) result += "0";
    result += String(second);

    // Millisecondes
    result += ".";
    if (millisecond < 100) result += "0";
    if (millisecond < 10) result += "0";
    result += String(millisecond);

    // Fuseau horaire
    if (showTimezone) {
      if (timezoneOffset == 0) {
        result += " GMT";
      } else {
        result += " GMT";
        if (timezoneOffset > 0) result += "+";
        result += String(timezoneOffset, 1);
      }
    }

    return result;
  }

  // Format court (style ISO 8601)
  String formatISO() const {
    String result = "";

    result += String(year) + "-";
    if (month < 10) result += "0";
    result += String(month) + "-";
    if (day < 10) result += "0";
    result += String(day) + "T";
    if (hour < 10) result += "0";
    result += String(hour) + ":";
    if (minute < 10) result += "0";
    result += String(minute) + ":";
    if (second < 10) result += "0";
    result += String(second);

    if (timezoneOffset == 0) {
      result += "Z";
    } else {
      if (timezoneOffset > 0) result += "+";
      else result += "-";
      float absOffset = abs(timezoneOffset);
      int hours = (int)absOffset;
      int minutes = (int)((absOffset - hours) * 60);
      if (hours < 10) result += "0";
      result += String(hours) + ":";
      if (minutes < 10) result += "0";
      result += String(minutes);
    }

    return result;
  }
};

// ============================================================
// Règles DST : région de calcul du changement d'heure
// ============================================================
enum DSTRegion {
  DST_REGION_NONE,        // Pas de changement d'heure
  DST_REGION_EUROPE,      // Règle UE : dernier dimanche de mars / octobre
  DST_REGION_US,          // Règle USA : 2ème dimanche de mars / 1er dimanche de novembre
  DST_REGION_AUSTRALIA    // Règle Sydney : 1er dimanche d'octobre / 1er dimanche d'avril
};

// ============================================================
// Structure pour définir une zone avec changement d'heure été/hiver
// ============================================================
struct TimezoneRule {
  const char* name;        // Nom de la zone (ex: "Europe/Paris")
  float winterOffset;      // Décalage en hiver
  float summerOffset;      // Décalage en été
  bool hasDST;             // A un changement d'heure été/hiver
  DSTRegion region;        // Région pour calculer la règle DST
  const char* winterAbbr;  // Abréviation hiver (ex: "CET")
  const char* summerAbbr;  // Abréviation été (ex: "CEST")

  // Vérifie si une date est en heure d'été pour l'Europe (règle UE)
  // Passage à l'heure d'été : dernier dimanche de mars à 01h00 UTC
  // Passage à l'heure d'hiver : dernier dimanche d'octobre à 01h00 UTC
  static bool isDSTEurope(int year, int month, int day, int hour) {
    // Avant mars ou après octobre : heure d'hiver
    if (month < 3 || month > 10) {
      return false;
    }

    // Entre avril et septembre : heure d'été
    if (month > 3 && month < 10) {
      return true;
    }

    // Mars : vérifier si après le dernier dimanche à 01h00 UTC
    if (month == 3) {
      int lastSun = DateTime::getLastSunday(year, 3);
      if (day < lastSun) return false;
      if (day > lastSun) return true;
      // Le jour même, vérifier l'heure (passage à 01h00 UTC)
      return hour >= 1;
    }

    // Octobre : vérifier si avant le dernier dimanche à 01h00 UTC
    if (month == 10) {
      int lastSun = DateTime::getLastSunday(year, 10);
      if (day < lastSun) return true;
      if (day > lastSun) return false;
      // Le jour même, vérifier l'heure (passage à 01h00 UTC)
      return hour < 1;
    }

    return false;
  }

  // Vérifie si une date est en heure d'été pour les USA
  // Passage à l'heure d'été : 2ème dimanche de mars à 02h00 local
  // Passage à l'heure d'hiver : 1er dimanche de novembre à 02h00 local
  static bool isDSTUSA(int year, int month, int day, int hour) {
    // Avant mars ou après novembre : heure d'hiver
    if (month < 3 || month > 11) {
      return false;
    }

    // Entre avril et octobre : heure d'été
    if (month > 3 && month < 11) {
      return true;
    }

    // Mars : trouver le 2ème dimanche
    if (month == 3) {
      int firstDay = DateTime::computeDayOfWeek(year, 3, 1);
      int firstSunday = (firstDay == 0) ? 1 : (8 - firstDay);
      int secondSunday = firstSunday + 7;

      if (day < secondSunday) return false;
      if (day > secondSunday) return true;
      return hour >= 2;
    }

    // Novembre : trouver le 1er dimanche
    if (month == 11) {
      int firstDay = DateTime::computeDayOfWeek(year, 11, 1);
      int firstSunday = (firstDay == 0) ? 1 : (8 - firstDay);

      if (day < firstSunday) return true;
      if (day > firstSunday) return false;
      return hour < 2;
    }

    return false;
  }

  // Vérifie si une date est en heure d'été pour l'Australie (Sydney)
  // Passage à l'heure d'été : 1er dimanche d'octobre à 02h00 local
  // Passage à l'heure d'hiver : 1er dimanche d'avril à 03h00 local
  static bool isDSTAustralia(int year, int month, int day, int hour) {
    // Entre novembre et mars : heure d'été
    if (month >= 11 || month <= 3) {
      if (month == 4) {
        int firstDay = DateTime::computeDayOfWeek(year, 4, 1);
        int firstSunday = (firstDay == 0) ? 1 : (8 - firstDay);
        if (day < firstSunday) return true;
        if (day > firstSunday) return false;
        return hour < 3;
      }
      if (month == 10) {
        int firstDay = DateTime::computeDayOfWeek(year, 10, 1);
        int firstSunday = (firstDay == 0) ? 1 : (8 - firstDay);
        if (day < firstSunday) return false;
        if (day > firstSunday) return true;
        return hour >= 2;
      }
      return (month >= 11 || month <= 3);
    }

    return false;
  }

  // Obtient le décalage horaire en tenant compte de l'heure d'été
  float offsetAt(const DateTime &gmtTime) const {
    if (!hasDST) {
      return winterOffset;
    }

    bool isDST = false;

    // Déterminer la règle DST à appliquer selon la région
    switch (region) {
      case DST_REGION_EUROPE:
        isDST = isDSTEurope(gmtTime.year, gmtTime.month, gmtTime.day, gmtTime.hour);
        break;
      case DST_REGION_US:
        isDST = isDSTUSA(gmtTime.year, gmtTime.month, gmtTime.day, gmtTime.hour);
        break;
      case DST_REGION_AUSTRALIA:
        isDST = isDSTAustralia(gmtTime.year, gmtTime.month, gmtTime.day, gmtTime.hour);
        break;
      case DST_REGION_NONE:
      default:
        isDST = false;
        break;
    }

    return isDST ? summerOffset : winterOffset;
  }

  // Indique si la date GMT donnée est en heure d'été
  bool isSummerTime(const DateTime &gmtTime) const {
    return offsetAt(gmtTime) == summerOffset;
  }

  // Convertit un timestamp en DateTime avec gestion automatique de l'été/hiver
  DateTime toLocal(double timestamp) const {
    // D'abord obtenir l'heure GMT
    DateTime gmtTime = DateTime::fromTimestamp(timestamp, 0.0);

    // Calculer le bon décalage horaire
    float offset = offsetAt(gmtTime);

    // Convertir avec le bon décalage
    return DateTime::fromTimestamp(timestamp, offset);
  }

  // Retourne l'abréviation du fuseau (ex: "CEST" / "CET", "EDT" / "EST")
  String formatAbbreviation(const DateTime &gmtTime) const {
    return isSummerTime(gmtTime) ? String(summerAbbr) : String(winterAbbr);
  }
};

// ============================================================
// Liste de serveurs NTP publics recommandés
// ============================================================
namespace NTPServers {
  // Serveurs Google (anycast, très rapides)
  const char* GOOGLE_1 = "time.google.com";
  const char* GOOGLE_2 = "time1.google.com";
  const char* GOOGLE_3 = "time2.google.com";
  const char* GOOGLE_4 = "time3.google.com";
  const char* GOOGLE_5 = "time4.google.com";

  // Serveurs Cloudflare (anycast, très rapides)
  const char* CLOUDFLARE = "time.cloudflare.com";

  // Serveurs d'infrastructures (anycast/réseaux privés)
  const char* APPLE = "time.apple.com";
  const char* MICROSOFT = "time.windows.com";
  const char* FACEBOOK = "time.facebook.com";

  // Pool NTP (serveurs distribués mondialement)
  const char* POOL_GLOBAL = "pool.ntp.org";
  const char* POOL_EUROPE = "europe.pool.ntp.org";
  const char* POOL_FRANCE = "fr.pool.ntp.org";
  const char* POOL_NORTH_AMERICA = "north-america.pool.ntp.org";
  const char* POOL_ASIA = "asia.pool.ntp.org";

  // Serveurs NTP français (SYRTE - Observatoire de Paris)
  const char* OBSPM_PRIMARY = "ntp-p1.obspm.fr";    // Strate 1
  const char* OBSPM_SECONDARY = "ntp.obspm.fr";     // Strate 2

  // Serveurs NTP allemands (PTB - Physikalisch-Technische Bundesanstalt)
  const char* PTB_1 = "ntp1.ptb.de";        // Strate 1
  const char* PTB_2 = "ptbtime2.ptb.de";    // Strate 1

  // Serveurs NIST (USA)
  const char* NIST_1 = "time.nist.gov";
  const char* NIST_2 = "time-a.nist.gov";
  const char* NIST_3 = "time-b.nist.gov";
  const char* NIST_4 = "time-c.nist.gov";
  const char* NIST_5 = "time-d.nist.gov";

  // Serveur NTP chinois (Alibaba)
  const char* ALIYUN = "ntp.aliyun.com";

  // Serveurs NTP.org
  const char* NTP_ORG_0 = "0.pool.ntp.org";
  const char* NTP_ORG_1 = "1.pool.ntp.org";
  const char* NTP_ORG_2 = "2.pool.ntp.org";
  const char* NTP_ORG_3 = "3.pool.ntp.org";
}

// ============================================================
// Quelques fuseaux horaires prédéfinis (décalages fixes)
// ============================================================
namespace Timezone {
  const float GMT = 0.0;
  const float CET = 1.0;      // Europe Centrale (Paris en hiver)
  const float CEST = 2.0;     // Europe Centrale été (Paris en été)
  const float EET = 2.0;      // Europe de l'Est
  const float EST = -5.0;     // Eastern Standard Time (New York)
  const float EDT = -4.0;     // Eastern Daylight Time (New York été)
  const float PST = -8.0;     // Pacific Standard Time (Los Angeles)
  const float PDT = -7.0;     // Pacific Daylight Time (Los Angeles été)
  const float JST = 9.0;      // Japan Standard Time (Tokyo)
  const float AEST = 10.0;    // Australian Eastern Standard Time (Sydney)
  const float AEDT = 11.0;    // Australian Eastern Daylight Time (Sydney été)
  const float IST = 5.5;      // India Standard Time
  const float CST_China = 8.0; // China Standard Time (Beijing)
}

// ============================================================
// Définition des zones avec règles DST (Daylight Saving Time)
// ============================================================
namespace TimezoneRules {
  const TimezoneRule EUROPE_PARIS =    {"Europe/Paris",        1.0,  2.0,  true,  DST_REGION_EUROPE,    "CET",  "CEST"};
  const TimezoneRule EUROPE_LONDON =   {"Europe/London",       0.0,  1.0,  true,  DST_REGION_EUROPE,    "GMT",  "BST"};
  const TimezoneRule US_EASTERN =      {"America/New_York",    -5.0, -4.0, true,  DST_REGION_US,        "EST",  "EDT"};
  const TimezoneRule US_PACIFIC =      {"America/Los_Angeles", -8.0, -7.0, true,  DST_REGION_US,        "PST",  "PDT"};
  const TimezoneRule AUSTRALIA_SYDNEY ={"Australia/Sydney",    10.0, 11.0, true,  DST_REGION_AUSTRALIA, "AEST", "AEDT"};
  const TimezoneRule ASIA_TOKYO =      {"Asia/Tokyo",          9.0,  9.0,  false, DST_REGION_NONE,      "JST",  "JST"};
  const TimezoneRule ASIA_SHANGHAI =   {"Asia/Shanghai",       8.0,  8.0,  false, DST_REGION_NONE,      "CST",  "CST"};
  const TimezoneRule ASIA_DUBAI =      {"Asia/Dubai",          4.0,  4.0,  false, DST_REGION_NONE,      "GST",  "GST"};
}

// ============================================================
// Client NTP de précision
// Encapsule la couche réseau : UDP, résolution DNS, RTT.
// ============================================================
class NTP_Precision {
private:
  String _host;                    // Serveur NTP par défaut
  byte _timeout;                   // Délai d'attente en secondes
  uint16_t _localPort;             // Port UDP local
  NTP_UDP_CLASS _udp;              // Socket UDP (WiFiUDP ou EthernetUDP)
  byte _packetBuffer[NTP_PACKET_SIZE];  // Tampon du paquet NTP
  String _lastDebug;               // Dernier message de debug
  unsigned long _lastRTT;          // Dernier RTT mesuré (ms)

  // ---- Horloge synthétique interne (RFC 5905) ----
  // Le client n'a pas de RTC : on fabrique une échelle de temps locale en
  // ancrant une époque Unix sur la dernière synchronisation, puis en la
  // faisant progresser avec millis() (quartz ESP8266 ~ ±20-30 ppm).
  double _clockBaseEpoch;          // Époque Unix à l'ancrage
  unsigned long _clockBaseMillis;  // millis() à l'ancrage
  bool _clockSynced;               // Horloge initialisée ?

  // ---- État des métriques de stabilité ----
  double _lastOffset;              // Dernier offset θ (s) -> pour le jitter
  double _jitter;                  // Gigue estimée (s)
  bool _offsetSeeded;              // Une référence d'offset fiable existe-t-elle ?

  // Décode un timestamp NTP 64 bits (secondes + fraction) en époque Unix
  double readNTPTimestamp(int offset) {
    unsigned long sec = ((unsigned long)word(_packetBuffer[offset], _packetBuffer[offset + 1]) << 16)
                        | (unsigned long)word(_packetBuffer[offset + 2], _packetBuffer[offset + 3]);
    unsigned long frac = ((unsigned long)word(_packetBuffer[offset + 4], _packetBuffer[offset + 5]) << 16)
                         | (unsigned long)word(_packetBuffer[offset + 6], _packetBuffer[offset + 7]);
    return (double)(sec - 2208988800UL) + NTPTime::fractionToSeconds(frac);
  }

  // Écrit une époque Unix en timestamp NTP 64 bits big-endian (champ Transmit)
  void writeNTPTimestamp(int offset, double unixEpoch) {
    double ntp = unixEpoch + 2208988800UL;
    unsigned long sec = (unsigned long)ntp;
    unsigned long frac = (unsigned long)((ntp - (unsigned long)ntp) * 4294967296.0);
    _packetBuffer[offset]     = (sec >> 24) & 0xFF;
    _packetBuffer[offset + 1] = (sec >> 16) & 0xFF;
    _packetBuffer[offset + 2] = (sec >> 8) & 0xFF;
    _packetBuffer[offset + 3] = sec & 0xFF;
    _packetBuffer[offset + 4] = (frac >> 24) & 0xFF;
    _packetBuffer[offset + 5] = (frac >> 16) & 0xFF;
    _packetBuffer[offset + 6] = (frac >> 8) & 0xFF;
    _packetBuffer[offset + 7] = frac & 0xFF;
  }

  // Retourne l'heure actuelle estimée par l'horloge synthétique (0 si non ancrée)
  double nowEpoch() {
    if (!_clockSynced) return 0.0;
    return _clockBaseEpoch + (double)(millis() - _clockBaseMillis) / 1000.0;
  }

  // Résolution DNS abstraite selon la plateforme :
  //   - WiFi  (ESP8266/ESP32/Pico W) : WiFi.hostByName() (1 = succès)
  //   - Ethernet (AVR, ...)           : DNSClient.getHostByName() (1 = succès)
  bool resolveHostIP(const char* hostname, IPAddress &resolvedIP) {
#if defined(ARDUINO_ARCH_ESP8266) || defined(ARDUINO_ARCH_ESP32) || defined(ARDUINO_ARCH_RP2040)
    return (WiFi.hostByName(hostname, resolvedIP) == 1);
#else
    DNSClient dns;
    dns.begin(Ethernet.dnsServerIP());
    return (dns.getHostByName(hostname, resolvedIP) == 1);
#endif
  }

  // =====================================================================
  // Construit le paquet NTP (RFC 5905), envoie la requête UDP et mesure
  // le RTT pour produire un timestamp compensé à la milliseconde.
  //
  // --- Différence NTP "classique" vs NTP "précision" ---------------------
  //
  // NTP classique :
  //   - ne lit que les SECONDES entières du champ "Transmit Timestamp"
  //     (octets 40..43) -> résolution de 1 seconde ;
  //   - ignore la fraction (0..2^32-1) et le RTT -> l'heure "dérive" du
  //     temps de transit réseau (souvent 10..100 ms non corrigés).
  //
  // NTP précision (ce client) :
  //   1) Lit le timestamp serveur complet sur 64 bits : secondes (40..43)
  //      + fraction de seconde sur 32 bits (44..47). La fraction est en
  //      virgule fixe sur 2^32 (RFC 5905) : sa résolution est de 2^-32 s
  //      soit ~232 picosecondes -> l'heure sub-seconde est conservée.
  //   2) Mesure le RTT complet (time_received - time_sent) à l'aide de
  //      millis() (compteur monotone depuis le boot, valable car on ne
  //      mesure qu'une DURÉE, pas une heure absolue).
  //   3) Applique une compensation symétrique du délai réseau :
  //      delay = RTT / 2. Cela suppose un chemin aller/retour symétrique
  //      (T2-T1 ~ T3-T4) et "centre" le timestamp sur l'instant médian
  //      de l'aller-retour au lieu de l'heure brute de réception.
  //
  // --- Format du paquet NTP (48 octets, réseau big-endian) ---------------
  //   [ 0]   LI(2b) | VN(3b) | Mode(3b)  : 0b11100011 = LI=3, NTPv4, client
  //   [ 1]   Stratum (0 = non synchronisé, 1 = strate 1, 2..15 = strates)
  //   [ 2]   Poll interval (log2 secondes) : 6 = 64 s
  //   [ 3]   Precision (log2 secondes) : 0xEC = -20 -> 2^-20 ~ 0.95 µs
  //   [ 4..7]  Root Delay          [ 8..11] Root Dispersion
  //   [12..15] Reference ID        (identification de la source)
  //   [16..23] Reference Timestamp (dernière sync de la source)
  //   [24..31] Origin Timestamp    (T1 = echo de notre Transmit)
  //   [32..39] Receive Timestamp   (T2 = réception côté serveur)
  //   [40..47] Transmit Timestamp  (T3 = émission côté serveur)
  //   - La réponse est envoyée sur le port 123 (NTP), requête depuis
  //     notre port UDP local (_localPort, 8888 par défaut).
  // =====================================================================
  NTPTime request(const byte address[4], byte timeout) {
    NTPTime result;
    result.valid = false;
    result.seconds = 0;
    result.fraction = 0;
    result.timestamp = 0.0;
    result.roundTripMs = 0;

    // ---------- Construction du paquet de requête (48 octets) ----------
    memset(_packetBuffer, 0, NTP_PACKET_SIZE);

    // Octet 0 : LI=11 (état inconnu "unsynchronized"), VN=100 (NTPv4),
    // Mode=011 (client). 0b11100011.
    _packetBuffer[0] = 0b11100011;

    // Octet 1 : Stratum = 0 (n'a pas de sens côté client, mais reste 0).
    _packetBuffer[1] = 0;

    // Octet 2 : Poll interval = 6 -> demande d'un poll de 2^6 = 64 s.
    _packetBuffer[2] = 6;

    // Octet 3 : Precision = 0xEC = -20 en log2 -> résolution 2^-20 s.
    _packetBuffer[3] = 0xEC;

    // Octets 12..15 : Reference ID. Valeur libre côté client, utilisée
    // par certains serveurs pour vérifier que la requête est bien formée.
    _packetBuffer[12] = 49;
    _packetBuffer[13] = 0x4E;
    _packetBuffer[14] = 49;
    _packetBuffer[15] = 52;

    // ---------- Timestamp de transmission client (T1) ----------
    // On renseigne notre heure locale (horloge synthétique) dans le champ
    // Transmit (40..47). Le serveur le renverra tel quel dans le champ
    // Origin (24..31) de la réponse. C'est ce qui permet de calculer
    // l'offset θ et le RTT précis selon RFC 5905 (un client classique
    // laisse ce champ à 0 et ne peut donc pas calculer θ).
    double t1 = nowEpoch();
    writeNTPTimestamp(40, t1);

    // ---------- Envoi et mesure du temps de départ ----------
    _udp.begin(_localPort);
    _udp.beginPacket(address, 123);              // Port NTP = 123
    _udp.write(_packetBuffer, NTP_PACKET_SIZE);
    _udp.endPacket();

    // Marque T0 (départ réel). L'envoi UDP n'est PAS bloquant sur
    // ESP8266 : la trame part en arrière-plan, time_sent est donc le
    // vrai instant d'émission et pas celui de l'appel beginPacket.
    unsigned long time_sent = millis();

    // ---------- Attente de la réponse (fenêtre = timeout secondes) ----------
    while (millis() < ((timeout * 1000) + time_sent)) {
      int size_Packet = _udp.parsePacket();

      if (size_Packet >= NTP_PACKET_SIZE) {
        // RTT "brut" par millis() : T4 - T0 (mesure de durée, monotone).
        unsigned long time_received = millis();
        result.roundTripMs = time_received - time_sent;

        // Sauvegarde du Transmit T1 écrit en 40..47 (écho d'origine pour la
        // validation RFC 5905 §8) avant que le read n'écrase le buffer.
        byte t1Echo[8];
        memcpy(t1Echo, &_packetBuffer[40], 8);

        _udp.read(_packetBuffer, NTP_PACKET_SIZE);

        // ---------- Validation RFC 5905 §8 (patch LOCAL) ----------
        // Stratum : 1..15 obligatoire. Stratum 0 = kiss-o'-death / serveur non
        // synchronisé -> timestamps à zéro qui, décodés en unsigned long
        // (sec - 2208988800UL), wrappent à ~2,09e9 s et produisent un offset
        // aberrant qui empoisonnerait le filtre de gigue et l'ancre d'horloge.
        // Écho d'origine : les octets 24..31 doivent renvoyer exactement le
        // Transmit T1 écrit en 40..47 -> rejette les paquets étrangers ou
        // périmés (réponses de requêtes précédentes).
        if (_packetBuffer[1] < 1 || _packetBuffer[1] > 15 ||
            memcmp(&_packetBuffer[24], t1Echo, 8) != 0) {
          continue;
        }

        // ---------- Lecture des 4 timestamps de la réponse ----------
        // RFC 5905 : la réponse contient Origin (T1, echo de notre
        // Transmit), Receive (T2, réception côté serveur) et Transmit
        // (T3, émission côté serveur). T4 est l'instant de réception
        // côté client, pris sur notre horloge synthétique. Le champ
        // Origin (24..31) est un echo de notre T1 : on utilise notre
        // valeur locale t1 (plus fiable, à la microseconde près).
        double t2 = readNTPTimestamp(32);       // T2 : réception serveur
        double t3 = readNTPTimestamp(40);       // T3 : émission serveur
        double t4 = nowEpoch();                 // T4 : réception client

        // ---------- Offset θ et RTT précis (RFC 5905 §8) ----------
        //   θ   = ((T2 − T1) + (T3 − T4)) / 2   -> écart d'horloge serveur/client
        //   rtt = (T4 − T1) − (T3 − T2)          -> RTT réseau réel
        // (T1, T4 sur l'horloge client ; T2, T3 sur l'horloge serveur)
        double offset = ((t2 - t1) + (t3 - t4)) / 2.0;
        double rttPrecise = (t4 - t1) - (t3 - t2);
        double oneWayDelayMs = (rttPrecise / 2.0) * 1000.0;

        // ---------- Bornes de cohérence (patch LOCAL) ----------
        // Une mesure hors de ces plages est aberrante (réponse parasite,
        // réseau très instable) : on l'ignore pour ne pas toucher au filtre
        // de gigue ni à l'ancre de l'horloge synthétique.
        // ⚠️ Uniquement à partir de la 2ème sync (_clockSynced) : à la 1ère
        // sync l'horloge synthétique n'est pas ancrée (t1 = t4 = 0) et
        // l'offset est l'époque absolue (~1,7e9 s) — c'est NORMAL et c'est
        // ce qui sert à ancrer l'horloge (result.offset forcé à 0, filtre
        // de gigue non alimenté).
        if (_clockSynced && (fabs(offset) > 1.0 || result.roundTripMs > 1000)) {
          continue;
        }

        // ---------- Secondes / fraction brutes (compat) ----------
        // Le timestamp serveur T3 reste décodé en secondes + fraction
        // (big-endian) pour conserver les champs seconds/fraction.
        unsigned long secWord1 = word(_packetBuffer[40], _packetBuffer[41]);
        unsigned long secWord2 = word(_packetBuffer[42], _packetBuffer[43]);
        unsigned long seconds = (secWord1 << 16) | secWord2;

        unsigned long fracWord1 = word(_packetBuffer[44], _packetBuffer[45]);
        unsigned long fracWord2 = word(_packetBuffer[46], _packetBuffer[47]);
        unsigned long fraction = (fracWord1 << 16) | fracWord2;

        // Conversion époque NTP (1900) -> époque Unix (1970) : 2208988800 s.
        seconds -= 2208988800UL;

        // ---------- Timestamp serveur compensé ----------
        // Heure serveur à l'instant de réception = T4 + θ (équivaut à une
        // compensation symétrique du demi-RTT quand le chemin est symétrique).
        result.timestamp = t4 + offset;

        // ---------- Gigue (jitter) ----------
        // Variante incrémentale du jitter RFC 5905 : filtre exponentiel
        // appliqué à la variation d'offset entre deux mesures consécutives.
        // Un serveur stable -> jitter faible et constant ; un jitter qui
        // monte signale une route instable ou un serveur dégradé.
        //
        // ATTENTION : avant la 1ère synchronisation, l'horloge synthétique
        // n'est pas ancrée -> l'offset du 1er échantillon est dans l'époque
        // absolue (~1.7e9 s) et non significatif. On ne sème donc PAS la
        // référence (_lastOffset) ni le filtre avec cette valeur :
        //   - 1er sync : offset ignoré (0), aucune référence posée ;
        //   - 2ème sync : pose la référence d'offset (baseline) ;
        //   - 3ème sync et suivantes : application du filtre de gigue.
        if (_clockSynced) {
          if (_offsetSeeded) {
            _jitter += (fabs(offset - _lastOffset) - _jitter) / 16.0;
            _lastOffset = offset;
          } else {
            _lastOffset = offset;
            _offsetSeeded = true;
          }

          // Sécurité (patch LOCAL) : purge d'un jitter résiduel aberrant en
          // une seule sync. Vu les bornes ci-dessus (|offset| < 1 s), le
          // jitter légitime ne peut pas dépasser ~2 s.
          if (_jitter > 1.0) _jitter = 0.0;
        }

        result.seconds = seconds;
        result.fraction = fraction;
        result.offset = _clockSynced ? offset : 0.0;  // 1er échantillon biaisé -> 0
        result.jitter = _jitter;
        result.oneWayDelayMs = oneWayDelayMs;
        result.valid = true;
        _lastRTT = result.roundTripMs;

        // ---------- Ancrage de l'horloge synthétique ----------
        // Après une mesure valide, on recalibre l'horloge interne sur le
        // timestamp compensé : elle servira de référence pour T1/T4 des
        // prochaines requêtes et pour nowEpoch().
        _clockBaseEpoch = result.timestamp;
        _clockBaseMillis = time_received;
        _clockSynced = true;

        // ---------- Message de debug de la mesure ----------
        _lastDebug = "";
        _lastDebug += "RTT: ";
        _lastDebug += result.roundTripMs;
        _lastDebug += "ms / RTT précis: ";
        _lastDebug += String(rttPrecise * 1000.0, 3);
        _lastDebug += "ms / Offset: ";
        _lastDebug += String(result.offset * 1000.0, 3);
        _lastDebug += "ms / Jitter: ";
        _lastDebug += String(_jitter * 1000.0, 3);
        _lastDebug += "ms / Fraction: ";
        _lastDebug += String(NTPTime::fractionToSeconds(fraction) * 1000.0, 3);
        _lastDebug += "ms";

        String ip_NTP_Str = String(address[0]) + '.' + String(address[1]) + '.'
                            + String(address[2]) + '.' + String(address[3]);
        _lastDebug += " / " + ip_NTP_Str;

        _udp.stop();
        break;
      }
      delay(10);   // Petite attente entre chaque poll du socket UDP
    }

    _udp.stop();
    return result;
  }

public:
  // Constructeur : serveur NTP par défaut, timeout (s) et port UDP local
  NTP_Precision(const char* host = NTPServers::GOOGLE_1, byte timeout = 4, uint16_t localPort = 8888)
    : _host(host), _timeout(timeout), _localPort(localPort) {
    _lastRTT = 0;
    _clockBaseEpoch = 0.0;
    _clockBaseMillis = 0;
    _clockSynced = false;
    _lastOffset = 0.0;
    _jitter = 0.0;
    _offsetSeeded = false;
  }

  // Retourne l'heure actuelle estimée par l'horloge synthétique interne
  // (valable uniquement après une première synchronisation réussie)
  double getNowEpoch() {
    return nowEpoch();
  }

  // Dernier écart d'horloge serveur - client mesuré (θ, en secondes)
  double getLastOffset() {
    return _lastOffset;
  }

  // Gigue estimée (jitter RFC 5905, en secondes) : stabilité du serveur
  double getJitter() {
    return _jitter;
  }

  // Résout une URL/hostname en adresse IP (byte[4])
  // Retourne true si la résolution a réussi, false sinon
  bool resolveHost(const char* hostname, byte* ipAddress) {
    IPAddress resolvedIP;

    Serial.print("🔍 Résolution DNS de '");
    Serial.print(hostname);
    Serial.print("'... ");

    if (resolveHostIP(hostname, resolvedIP)) {
      ipAddress[0] = resolvedIP[0];
      ipAddress[1] = resolvedIP[1];
      ipAddress[2] = resolvedIP[2];
      ipAddress[3] = resolvedIP[3];

      Serial.print("✅ Résolu : ");
      Serial.print(resolvedIP[0]); Serial.print(".");
      Serial.print(resolvedIP[1]); Serial.print(".");
      Serial.print(resolvedIP[2]); Serial.print(".");
      Serial.println(resolvedIP[3]);

      return true;
    } else {
      Serial.println("❌ Échec de résolution DNS");
      return false;
    }
  }

  // Résout une URL/hostname en IPAddress
  // Retourne true si la résolution a réussi, false sinon
  bool resolveHost(const char* hostname, IPAddress &resolvedIP) {
    Serial.print("🔍 Résolution DNS de '");
    Serial.print(hostname);
    Serial.print("'... ");

    if (resolveHostIP(hostname, resolvedIP)) {
      Serial.print("✅ Résolu : ");
      Serial.println(resolvedIP.toString());
      return true;
    } else {
      Serial.println("❌ Échec de résolution DNS");
      return false;
    }
  }

  // Requête NTP vers une adresse IP
  NTPTime sync(byte address[4], byte timeout) {
    return request(address, timeout);
  }

  // Requête NTP vers un hostname (résolution DNS automatique)
  NTPTime sync(const char* hostname, byte timeout) {
    byte ntp_server[4];
    NTPTime result;
    result.valid = false;

    if (resolveHost(hostname, ntp_server)) {
      result = request(ntp_server, timeout);
    } else {
      Serial.print("❌ Impossible de résoudre l'hôte NTP : ");
      Serial.println(hostname);
    }

    return result;
  }

  // Version String pour plus de flexibilité
  NTPTime sync(String hostname, byte timeout) {
    return sync(hostname.c_str(), timeout);
  }

  // Requête NTP vers le serveur par défaut configuré dans le constructeur
  NTPTime sync() {
    return sync(_host, _timeout);
  }

  // Helper : teste plusieurs serveurs et choisit le meilleur (RTT minimal)
  NTPTime syncBest(const char* servers[], int serverCount, byte timeout = 4) {
    NTPTime bestResult;
    bestResult.valid = false;
    unsigned long bestRTT = 999999;

    Serial.println("🔍 Test de plusieurs serveurs NTP pour trouver le meilleur...\n");

    for (int i = 0; i < serverCount; i++) {
      Serial.print("Test ");
      Serial.print(i + 1);
      Serial.print("/");
      Serial.print(serverCount);
      Serial.print(" : ");
      Serial.println(servers[i]);

      NTPTime result = sync(servers[i], timeout);

      if (result.valid) {
        Serial.print("  ✅ RTT: ");
        Serial.print(result.roundTripMs);
        Serial.println(" ms");

        if (result.roundTripMs < bestRTT) {
          bestRTT = result.roundTripMs;
          bestResult = result;
          Serial.println("  ⭐ Meilleur serveur pour l'instant !");
        }
      } else {
        Serial.println("  ❌ Échec");
      }
      Serial.println();
    }

    if (bestResult.valid) {
      Serial.print("🏆 Meilleur serveur sélectionné avec RTT de ");
      Serial.print(bestRTT);
      Serial.println(" ms\n");
    } else {
      Serial.println("❌ Aucun serveur n'a répondu\n");
    }

    return bestResult;
  }

  // Retourne uniquement les secondes Unix (0 si échec) depuis une IP
  unsigned long getUnixSeconds(byte address[4], byte timeout) {
    NTPTime result = sync(address, timeout);
    return result.valid ? result.seconds : 0;
  }

  // Retourne uniquement les secondes Unix (0 si échec) depuis un hostname
  unsigned long getUnixSeconds(const char* hostname, byte timeout) {
    NTPTime result = sync(hostname, timeout);
    return result.valid ? result.seconds : 0;
  }

  // Version String pour plus de flexibilité
  unsigned long getUnixSeconds(String hostname, byte timeout) {
    NTPTime result = sync(hostname, timeout);
    return result.valid ? result.seconds : 0;
  }

  // Retourne les secondes Unix du serveur par défaut (0 si échec)
  unsigned long getUnixSeconds() {
    return getUnixSeconds(_host, _timeout);
  }

  // Affiche le résumé résolution + heure NTP pour un serveur donné
  String affEpochSvrNTP(const char* serveur_ntp) {
    String p_ = "";
    IPAddress IP_find;
    String str_ntp = String(serveur_ntp);

    if (resolveHostIP(serveur_ntp, IP_find)) {
      p_ += str_ntp;
      p_ += " --> IP( ";
      p_ += IP_find.toString();
      p_ += " )\n";

      NTPTime ntpTime = sync(serveur_ntp, _timeout);
      if (ntpTime.valid) {
        p_ += ntpTime.format();
      } else {
        p_ += "Failed to get NTP time";
      }
    } else {
      p_ += str_ntp;
      p_ += " : dns lookup failed";
    }

    return p_;
  }

  // Dernier message de debug de la requête NTP
  String getLastDebugMessage() {
    return _lastDebug;
  }

  // Dernier RTT mesuré (ms)
  unsigned long lastRTT() {
    return _lastRTT;
  }
};

// Variable globale pour la zone locale (modifiable)
TimezoneRule LOCAL_TIMEZONE_RULE = TimezoneRules::EUROPE_PARIS;

#endif // NTP_PRECISION_H
