# NTP_Precision — Client NTP de précision multi-plateforme

*Version 1.0.3 — GPL-3.0-only — Auteur : Olivier FOURNET (Fo170)*

Librairie **header-only** (Arduino / PlatformIO) implémentant un client NTP **RFC 5905** de précision : timestamps sub-seconde, compensation du délai réseau, métriques de stabilité (offset, jitter, RTT précis) et fuseaux horaires avec gestion automatique de l'heure d'été/hiver (DST). Supporte les cores WiFi (ESP8266, ESP32, RP2040/Pico W) et les plateformes Ethernet (AVR + shield, …).

Le code, les commentaires et les logs série sont en **français**.

---

## 1. Pourquoi « précision » vs NTP classique ?

| | NTP classique | NTP_Precision |
|---|---|---|
| Résolution temporelle | 1 seconde (secondes entières) | Sub-seconde : fraction 32 bits → résolution 2⁻³² s (~232 ps) |
| Délai réseau | Ignoré (heure fausse du temps de transit) | RTT mesuré et compensé |
| Écart d'horloge | Non calculable | Offset θ (RFC 5905 §8) |
| Stabilité | Non mesurée | Jitter (gigue) estimé |
| Champs T1/T2 | Laissés à 0 | T1 écrit, T2/T3 lus → math complète |

## 2. Fonctionnalités

- **Requêtes NTP** : par IP, hostname (`const char*` ou `String`) ou serveur par défaut.
- **Timestamp Unix sub-seconde** (`double`) avec compensation du délai réseau.
- **Métriques RFC 5905** : offset θ, RTT précis `(T4−T1)−(T3−T2)`, transit mono-directionnel, jitter incrémental.
- **Horloge synthétique interne** (basée sur `millis()`) : le client n'a pas de RTC, mais fournit une échelle de temps locale (`getNowEpoch()`).
- **Fuseaux horaires + DST** : règles EU, USA, Australie, zones sans DST, avec abréviations (CET/CEST, EST/EDT, …).
- **Sélection du meilleur serveur** (`syncBest`) par RTT minimal.
- **Conversion & formatage** : timestamp ↔ date/heure, ISO 8601, affichage lisible.

## 3. Intégration

### 3.1 Comme dépendance PlatformIO (recommandé)

Librairie header-only publiée sur GitHub (org `Fo170`). Utiliser la **forme git complète** dans `lib_deps` (la forme courte `Fo170/NTP_Precision` ne se résout pas sur le registre PlatformIO) :

```ini
# platformio.ini
lib_deps =
    https://github.com/Fo170/NTP_Precision.git@1.0.3
```

Le fichier à inclure est unique :

```cpp
#include <NTP_Precision.h>
```

Le header est **autonome** : il inclut lui-même `Arduino.h` et la librairie réseau adaptée à la plateforme.

### 3.2 L'exemple du dépôt

Le projet `exemple/` est un sketch PlatformIO autonome (envs `esp12e` pour ESP8266, `esp32` pour ESP32) qui référence la librairie via `lib_extra_dirs` :

```ini
# exemple/platformio.ini
[env:esp12e]
platform = espressif8266
board = esp12e
framework = arduino
monitor_speed = 115200
lib_extra_dirs = ..          ; racine du dépôt (la librairie elle-même)

[env:esp32]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
lib_extra_dirs = ..
```

> ⚠️ Les includes réseau du sketch sont conditionnés par `ARDUINO_ARCH_*` (ESP8266 vs ESP32) ; l'exemple compile sur les deux.

### Plateformes supportées

La couche réseau est abstraite par macros de compilation :

| Plateforme | UDP | DNS |
|---|---|---|
| ESP8266 | `WiFiUDP` | `WiFi.hostByName()` |
| ESP32 | `WiFiUDP` | `WiFi.hostByName()` |
| RP2040 (Pico W, arduino-pico) | `WiFiUDP` | `WiFi.hostByName()` |
| Autres (AVR + shield Ethernet, …) | `EthernetUDP` | `DNSClient` (librairie Ethernet) |

Sélection automatique via `ARDUINO_ARCH_*` — aucun changement de code requis.

> ⚠️ **Ethernet (AVR, …)** : appeler `Ethernet.begin(...)` (DHCP) **avant** la première `sync()`/`resolveHost()`, pour que `Ethernet.dnsServerIP()` soit renseigné. Sans cela la résolution DNS échoue.

> ⚠️ **Cores WiFi** : l'exemple utilise les macros `__ssid__` / `__password__` fournies par le fichier partagé `connexions.h` (hors dépôt, dans le dossier parent `_INCLUDE_/Arduino/`) ; la connexion (`WiFi.begin`) doit être établie avant la première requête. Dans votre propre projet, fournissez ces deux macros (ou adaptez le sketch).

## 4. API publique

### `class NTP_Precision`

| Méthode | Description |
|---|---|
| `NTP_Precision(const char* host = NTPServers::GOOGLE_1, byte timeout = 4, uint16_t localPort = 8888)` | Constructeur : serveur, timeout (s), port UDP local |
| `NTPTime sync()` | Sync avec le serveur par défaut |
| `NTPTime sync(const char* host, byte timeout)` | Sync avec un hostname (DNS automatique) |
| `NTPTime sync(String host, byte timeout)` | Variante `String` |
| `NTPTime sync(byte address[4], byte timeout)` | Sync avec une adresse IP brute |
| `NTPTime syncBest(const char* servers[], int count, byte timeout = 4)` | Teste plusieurs serveurs, garde le meilleur RTT |
| `unsigned long getUnixSeconds()` / `(host, timeout)` / `(String, timeout)` / `(byte[4], timeout)` | Secondes Unix entières (0 si échec) |
| `bool resolveHost(const char* host, byte* ip)` / `(const char* host, IPAddress&)` | Résolution DNS |
| `String affEpochSvrNTP(const char* serveur)` | Résumé « résolution + heure » pour un serveur |
| `double getNowEpoch()` | Heure estimée par l'horloge synthétique (après 1ère sync) |
| `double getLastOffset()` | Dernier offset θ (s) |
| `double getJitter()` | Gigue estimée (s) |
| `unsigned long lastRTT()` | Dernier RTT brut (ms) |
| `String getLastDebugMessage()` | Détails de la dernière mesure (RTT, offset, jitter, IP) |

### `struct NTPTime` (résultat d'une mesure)

| Champ | Description |
|---|---|
| `seconds`, `fraction` | Secondes + fraction NTP (époque 1900, compat) |
| `double timestamp` | Timestamp **Unix** (secondes) compensé, sub-seconde |
| `unsigned long roundTripMs` | RTT brut (millis) |
| `double offset` | Écart d'horloge serveur↔client (θ, s) |
| `double jitter` | Gigue (s) |
| `double oneWayDelayMs` | Transit mono-directionnel (RTT précis/2, ms) |
| `bool valid` | Validité de la mesure |

Méthodes : `getMilliseconds()`, `getOffsetMs()`, `getJitterMs()`, `format()`, statiques `fractionToMs()` / `fractionToSeconds()`.

### `class DateTime` — conversions calendrier

- Statiques : `fromTimestamp(double, float offset = 0.0)`, `isLeapYear()`, `daysInMonth()`, `computeDayOfWeek()`, `getLastSunday(year, month)`.
- Méthodes : `toTimestamp()`, `toGMT()`, `toLocal(offset)`, `format(showTimezone = true)`, `formatISO()`.
- Champs : `year, month, day, hour, minute, second, millisecond, dayOfWeek (String), timezoneOffset`.

### `struct TimezoneRule` — fuseaux avec DST

- Champs : `name`, `winterOffset`, `summerOffset`, `hasDST`, `region` (`DSTRegion`), `winterAbbr`, `summerAbbr`.
- Méthodes : `offsetAt(DateTime&)`, `isSummerTime(DateTime&)`, `toLocal(timestamp)`, `formatAbbreviation(DateTime&)`, statiques DST `isDSTEurope/USA/Australia`.

### Constantes

- `namespace NTPServers` : serveurs Google (`GOOGLE_1..5`), Cloudflare, Apple, Microsoft, Facebook, pools (`POOL_GLOBAL/EUROPE/FRANCE/...`), OBSPM, PTB, NIST, Aliyun.
- `namespace Timezone` : décalages fixes (`GMT`, `CET`, `EST`, …).
- `namespace TimezoneRules` : `EUROPE_PARIS`, `EUROPE_LONDON`, `US_EASTERN`, `US_PACIFIC`, `AUSTRALIA_SYDNEY`, `ASIA_TOKYO`, `ASIA_SHANGHAI`, `ASIA_DUBAI`.
- `TimezoneRule LOCAL_TIMEZONE_RULE` : zone locale (défaut `Europe/Paris`), modifiable.

## 5. Exemples

```cpp
NTP_Precision ntp;                      // serveur par défaut : time.google.com

void loop() {
  NTPTime t = ntp.sync();               // mesure complète
  if (t.valid) {
    DateTime gmt = DateTime::fromTimestamp(t.timestamp);
    DateTime local = LOCAL_TIMEZONE_RULE.toLocal(t.timestamp);

    Serial.println(local.format());     // "Samedi 22 Août 2026 - 15:04:05.123 GMT+2"
    Serial.println(String(t.getOffsetMs(), 3) + " ms d'écart");
    Serial.println(String(t.getJitterMs(), 3) + " ms de gigue");
  }
  delay(30000);
}
```

```cpp
// Sélection du meilleur serveur (RTT minimal)
const char* servers[] = {
  NTPServers::GOOGLE_1,
  NTPServers::CLOUDFLARE,
  NTPServers::POOL_FRANCE
};
NTPTime best = ntp.syncBest(servers, 3, 4);
```

## 6. Métriques de stabilité (comment les lire)

- **RTT précis** `(T4−T1)−(T3−T2)` : délai réel du réseau, indépendant de la charge du serveur (T2/T3). Mesuré via les timestamps NTP, plus fiable que `millis()` brut.
- **Offset θ** `((T2−T1)+(T3−T4))/2` : écart entre l'horloge du serveur et celle du client. Une variation d'offset entre deux mesures révèle une **dérive**.
- **Jitter** : filtre exponentiel `jitter += (|Δθ| − jitter)/16`. Un serveur **stable** → jitter faible et constant ; un jitter qui monte signale une route instable ou un serveur dégradé.
- **Transit mono-directionnel** : `RTT/2` (valable si le chemin est symétrique).

> ⚠️ **Horloge synthétique** : sans RTC, l'horloge interne est ancrée sur la **1ère synchronisation** puis suivie par `millis()` (dérive du quartz ESP8266 ≈ ±20–30 ppm). Conséquences :
> - le timestamp compensé est correct dès la 1ère sync ;
> - le **1er offset est biaisé** par la constante d'ancrage → seules les mesures **relatives** (variations d'offset, jitter) sont fiables dès la 2ᵉ mesure ;
> - l'horloge est ré-ancrée à chaque `sync()` réussi pour borner la dérive.

## 7. Fichiers du projet

- `src/NTP_Precision.h` — **la librairie complète** (classes + constantes). Tout y vit (header-only, pas de `.cpp`).
- `exemple/src/main.cpp` — démo : test de plusieurs serveurs, timestamp Unix, métriques RFC 5905, conversion GMT/local et multi-fuseaux (voir section « Méthodes 1 à 4 »).
- `exemple/platformio.ini` — sketch exemple autonome (envs `esp12e` / `esp32`).
- `library.json` / `library.properties` / `keywords.txt` — métadonnées de publication PlatformIO / Arduino IDE.
- `LICENSE` — GPL-3.0-only.

> 🔑 Identifiants WiFi : l'exemple inclut `connexions.h` depuis le dossier partagé `_INCLUDE_/Arduino/` (hors dépôt, jamais publié). Voir §3.

## 8. Construction / test

La compilation se lance depuis le dossier `exemple/` (c'est le projet PlatformIO). Prérequis : `connexions.h` accessible (cf. §3.2) pour les identifiants WiFi.

```bash
cd exemple
pio run                        # compile tous les environnements
pio run -e esp12e              # compile uniquement l'ESP8266
pio run -e esp32               # compile uniquement l'ESP32
pio run -t upload -e esp32     # flash sur l'ESP32 branché
pio device monitor -e esp32    # console série, 115200 bauds
```

### Ce qui a été testé

| Test | Résultat |
|---|---|
| Compilation **ESP8266** (`env:esp12e`) | ✅ Sans erreur ni warning (RAM 39,1 %, Flash 27,5 %) |
| Compilation **ESP32** (`env:esp32`) | ✅ Sans erreur ni warning (RAM 13,8 %, Flash 57,5 %) |
| Démo sur matériel **ESP32** (upload + console) | ✅ 22/08/2026 : boot, WiFi, 4 serveurs NTP, méthodes 1–4, métriques, DST |
| Démo sur matériel **ESP8266** | ✅ Déroulement complet vu sur console série |

Détails du test matériel ESP32 :
- WiFi connecté (réseau Bbox) → `testMultipleNTPServers()` : Google, Cloudflare, fr.pool.ntp.org et ntp-p1.obspm.fr répondent tous.
- Timestamp Unix sub-seconde cohérent entre les méthodes (`getUnixSeconds`, `getNowEpoch`, `syncBest`).
- Métriques RFC 5905 cohérentes : offset ≈ 0–10 ms, jitter ≈ 1–6 ms, transit ≈ 10–20 ms (dépend du réseau).
- Conversions GMT/local et multi-fuseaux correctes (CEST, EDT, PDT, BST, JST, AEST + changement 2025).

> ⚠️ Un bug de jitter (valeurs énormes) a été détecté puis corrigé : le **1er échantillon** (horloge non ancrée) biaisait la référence d'offset et le filtre. Depuis la correction, le 1er sync pose la baseline (`offset` affiché à 0), le 2ᵉ pose la référence, le filtre s'applique ensuite — vérifier ce comportement après tout changement du code d'ancrage.

Le déroulé attendu sur console série : connexion WiFi → test de 4 serveurs (Google, Cloudflare, fr.pool, OBSPM) → timestamp Unix sub-seconde → métriques RFC 5905 (transit, offset, jitter) → conversions GMT/local et multi-fuseaux (DST) → Méthodes 2–4 (résolution DNS, `getUnixSeconds`, horloge synthétique, `syncBest`).

> Le comportement sur le matériel (RTT réels, offsets, jitter) dépend du réseau ; vérifier la stabilité sur plusieurs cycles (`loop()` toutes les 30 s).

## 9. Limites connues

- Pas de RTC → horloge synthétique (cf. §6), pas de maintien de l'heure hors alimentation.
- `sync()` est bloquant pendant le timeout si le serveur ne répond pas.
- Le jitter est un estimateur global côté client (mélange les serveurs s'ils sont interrogés en alternance) — pour une évaluation par serveur, garder un `NTP_Precision` dédié par cible.
- Sur plateforme **Ethernet**, `Ethernet.begin(...)` (DHCP) doit être appelé avant toute `sync()`/`resolveHost()` pour la résolution DNS.
- Les macros `DST_*` de la toolchain Xtensa (`sys/time.h`) imposent les noms d'enum `DST_REGION_*` — ne pas les renommer.
- Ne modifie **pas** l'horloge système : `configTzTime()` reste nécessaire pour le TLS (certificats). L'horloge synthétique interne sert uniquement à la précision.

## 10. Correctif v1.0.1 — validation RFC 5905 §8 des réponses NTP

> **Bug** : `request()` acceptait **n'importe quel paquet UDP ≥ 48 o** comme réponse NTP valide, sans les tests RFC 5905 §8. Une réponse **stratum 0** (kiss-o'-death / serveur non synchronisé, timestamps à zéro) faisait wrapper `sec − 2208988800UL` en unsigned long (~2,09e9 s) → **offset aberrant ~3e8 s** qui empoisonnait le filtre de gigue (décroissance 1/16 par sync, ~6-10 h pour s'effacer — jitter affiché en milliards de ms).

> **Correctifs** :
> - **Validation stratum (1..15)** : refuse le stratum 0 (kiss-o'-death).
> - **Écho d'origine T1** : octets 24..31 == 40..47 (le paquet doit répondre à notre requête).
> - **Bornes de cohérence** : `|offset| < 1 s` et RTT < 1000 ms, appliquées **à partir de la 2ᵉ sync** (`_clockSynced`) — à la 1ʳᵉ sync l'offset est l'époque absolue ~1,7e9 s (normal, c'est elle qui ancre l'horloge synthétique ; `result.offset` forcé à 0).
> - **Purge `_jitter` > 1 s en une sync** — une mesure rejetée ne touche **ni** le filtre de gigue **ni** l'ancre d'horloge.

## 11. Correctif v1.0.3 — garde d'inclusion manquante

> **Bug** : `NTP_Precision.h` n'avait **aucune garde d'inclusion**. Conséquences :
> - **double inclusion dans la même unité de traduction** → `redefinition of 'NTPTime' / 'DateTime' / 'TimezoneRule' / 'NTP_Precision'` ;
> - **inclusion depuis deux unités de traduction** → `multiple definition of 'LOCAL_TIMEZONE_RULE'` à l'édition de liens (c'est une globale à linkage **externe**, définie en fin de fichier).

> **Correctif** : garde classique `#ifndef NTP_PRECISION_H` / `#define NTP_PRECISION_H` … `#endif // NTP_PRECISION_H`, alignée sur les autres librairies `Fo170/*`. **Le corps du fichier est inchangé.**

> **Portée** : aucune pour un projet à une seule unité de compilation (le cas le plus courant) ; le correctif rend le header utilisable depuis plusieurs `.cpp` — même piège que `CompileDateHeure.h`, qui doit pour sa part rester dans une seule unité.

## 12. Évolutions

L'historique complet des versions (v1.0.3, v1.0.2, v1.0.1, v1.0.0, …) est détaillé dans le fichier **[CHANGELOG.md](CHANGELOG.md)**.
