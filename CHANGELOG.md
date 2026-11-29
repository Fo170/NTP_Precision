# Changelog

## [1.0.3] - 2026-10-30

### 🐛 Fixed — garde d'inclusion manquante

`NTP_Precision.h` n'avait aucune garde d'inclusion : une double inclusion
(ou une inclusion depuis deux unités de traduction) provoquait des erreurs
de redéfinition (`NTPTime`, `DateTime`, `TimezoneRule`, `NTP_Precision`,
`LOCAL_TIMEZONE_RULE`).

Ajout de la garde classique `#ifndef NTP_PRECISION_H` / `#define NTP_PRECISION_H`
… `#endif // NTP_PRECISION_H`, alignée sur les autres librairies `Fo170/*`.
Le corps du fichier est inchangé (vérifié par comparaison du prétraitement).

### 🏷️ Divers

- Version `1.0.2` → `1.0.3` (`library.json` + `library.properties`)

---

## [1.0.2] - 2026-10-17

### ✨ Added — macro de version `__<LIB>_H_VERSION__`

Chaque header déclare désormais sa version via une macro préprocesseur,
source **unique** (un projet hôte peut l'agréger, ex. page `/version`).

### 🏷️ Divers

- Version `1.0.1` → `1.0.2` (`library.json` + `library.properties`)

---

## [1.0.1] - 2026-08-28
### Corrigé
- **Validation RFC 5905 §8 des réponses NTP** : `request()` acceptait n'importe quel paquet UDP ≥ 48 octets comme réponse valide. Une réponse **stratum 0** (*kiss-o'-death* / serveur non synchronisé, timestamps à zéro) faisait wrapper `sec - 2208988800UL` en `unsigned long` (~2,09e9 s) → offset aberrant ~3e8 s qui empoisonnait le filtre de gigue (~6-10 h pour s'effacer).
- Ajout des tests : **stratum 1..15**, **écho d'origine T1** (octets 24..31 == 40..47), **bornes de cohérence** (`|offset| < 1 s`, `RTT < 1000 ms`) appliquées à partir de la 2ᵉ sync (`_clockSynced`) — à la 1ʳᵉ sync l'offset est l'époque absolue (~1,7e9 s), c'est normal — et **purge d'un jitter résiduel > 1 s**.
- Une mesure rejetée ne modifie **ni le filtre de gigue ni l'ancre de l'horloge synthétique**.

## [1.0.0] - 2026-08-22
### Ajouté
- Refonte en **librairie header-only** `NTP_Precision` (un seul `src/NTP_Precision.h`, tout en `inline`, sans `.cpp`).
- Refactorisation depuis le sketch monolithique vers **librairie + exemple** (`exemple/`), exemple compilable sur ESP8266 (`esp12e`) et ESP32 (`esp32dev`).
- Fichiers de publication PlatformIO : `library.json`, `library.properties`, `LICENSE` (GPL-3.0-only), `keywords.txt`.

### Corrigé
- Exemple reconstruit : le sketch est désormais dans `exemple/src/main.cpp` et la librairie est résolue via `lib_extra_dirs` (l'exemple ne compilait plus après la refonte).
- Nettoyage de `exemple/platformio.ini` : suppression des dépendances inutilisées (`ESP8266HTTPUpdateServer`, `ArduinoJson`, `ESP8266WebServer`, `ESP8266mDNS`).


