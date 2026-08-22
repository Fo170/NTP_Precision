# Changelog

## [1.0.0] - 2026-08-22
### Ajouté
- Refonte en **librairie header-only** `NTP_Precision` (un seul `src/NTP_Precision.h`, tout en `inline`, sans `.cpp`).
- Refactorisation depuis le sketch monolithique vers **librairie + exemple** (`exemple/`), exemple compilable sur ESP8266 (`esp12e`) et ESP32 (`esp32dev`).
- Fichiers de publication PlatformIO : `library.json`, `library.properties`, `LICENSE` (GPL-3.0-only), `keywords.txt`.

### Corrigé
- Exemple reconstruit : le sketch est désormais dans `exemple/src/main.cpp` et la librairie est résolue via `lib_extra_dirs` (l'exemple ne compilait plus après la refonte).
- Nettoyage de `exemple/platformio.ini` : suppression des dépendances inutilisées (`ESP8266HTTPUpdateServer`, `ArduinoJson`, `ESP8266WebServer`, `ESP8266mDNS`).

### Sécurité
- Identifiants WiFi (`__ssid__`/`__password__`) déplacés hors du dépôt dans le fichier partagé `_INCLUDE_/Arduino/connexions.h` — plus aucune donnée sensible dans le référentiel.
