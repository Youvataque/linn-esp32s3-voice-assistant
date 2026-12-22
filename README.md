# Linn — Robot compagnon vocal sur ESP32-S3

**Linn** est un mini robot compagnon vocal embarqué sur **ESP32-S3**, construit avant tout dans un objectif d'**apprentissage pratique de l'embarqué** : C++ embarqué, FreeRTOS dual-core, bus matériels (I2S full-duplex, SPI DMA), traitement du signal audio (AEC / suppression de bruit), IA embarquée (TFLite Micro) et conception électronique.

Le robot agit comme une interface physique (micro, haut-parleur et écran animé) connectée en WebSocket à un serveur **[Pipecat](https://github.com/pipecat-ai/pipecat)** (pipeline vocal temps réel), lui-même branché sur **Hermes** (agent IA / cerveau).

```
┌──────────────────────────────────┐       WebSocket (PCM 16 kHz + JSON)       ┌───────────┐       ┌────────┐
│           Linn (ESP32-S3)        │ ◄───────────────────────────────────────► │  Pipecat  │ ◄───► │ Hermes │
│  Micro · HP · Écran · WakeWord   │       HTTP REST (http://linn.local)       │ (STT/TTS) │       │  (IA)  │
└──────────────────────────────────┘                                           └───────────┘       └────────┘
```

---

## Fonctionnalités actuelles

- **Mot de réveil 100 % local (`"ok linn"`)** : inférence embarquée `microWakeWord v2` (TFLite Micro + accélération SIMD `ESP-NN` en PSRAM + `esp-micro-speech-features`). Le WebSocket Pipecat ne s'ouvre qu'à la détection et se referme automatiquement en fin de conversation (`HANGUP` / `IDLE_TIMEOUT`).
- **Audio temps réel full-duplex + annulation d'écho (AEC)** : micro INMP441 et ampli MAX98357A synchronisés sur un unique bus I2S partagé (16 kHz, 32-bit mono), filtrés en continu par **ESP-AFE** (AEC VoIP haute performance + WebRTC Noise Suppression) pour éviter que Linn ne s'entende parler.
- **Visage CRT animé à 30 FPS** : rendu vectoriel procédural couleur (`LovyanGFX` + double-buffer `LGFX_Sprite` en PSRAM / DMA) sur écran **ST7789 1.9" 320×170 IPS** (grille phosphorée, faisceau de balayage, scanlines, flash d'allumage CRT, transitions par ressorts amortis).
  - **12 émotions animées en boucle** : `neutral`, `happy`, `content`, `angry`, `ashamed`, `zen`, `thinking`, `confused`, `listening`, `speaking`, `surprised`, `sleeping`.
  - **Gestion d'énergie écran** : retour en `sleeping` hors session, puis mise hors tension matérielle du ST7789 (`SLPIN` + rétroéclairage coupé) après **10 min** sans connexion WebSocket, avec réveil instantané + flash CRT dès la détection de `"ok linn"`.
- **API HTTP embarquée (`http://linn.local`)** : protégée par header `X-API-Key` et documentée dans [`openApi/openapi.yaml`](openApi/openapi.yaml) (`GET /health`, `GET /emotionsList`, `POST /setEmotion`, `POST /playSound`, `POST /updateVolume`).

---

## Architecture logicielle & FreeRTOS

Le projet sépare strictement matériel, données, services purs, contrôleurs HTTP et workers temps réel :

```
include/
├── config/       # Brochage (Pins.hpp), drivers SPI/I2S (ScreenConfig, AudioBusConfig), Secrets.hpp (non commité)
├── assets/       # Émotions, patterns/rendu CRT du visage, modèle TFLite "ok linn" en Flash
├── types/        # Structures de données (AudioChunk, FacePose)
├── services/
│   ├── primitive/# Services autonomes (Mic, Speaker, Afe, WakeWord, Face, Network, WebServer, Ws)
│   └── bridge/   # Protocole métier Pipecat (PipecatWsService)
├── controllers/  # Routes HTTP REST + validation JSON & clé API
└── workers/      # Tâches FreeRTOS (Mic, Speaker, Face, Pipecat, WebServer)
```

### Répartition Dual-Core (ESP32-S3)

| Core | Tâches FreeRTOS | Rôle |
| :---: | :--- | :--- |
| **Core 0** | `PipecatWorker` (prio 2), `WebServerWorker` (prio 1), pile Wi-Fi | Orchestration réseau WebSocket/HTTP et inférence wakeword `"ok linn"` en veille (jamais en même temps que le streaming WS) |
| **Core 1** | `ESP-AFE` (prio 3), `SpeakerWorker` (prio 3), `MicFeed` / `MicFetch` (prio 2), `FaceWorker` (prio 1) | Audio temps réel I2S DMA, annulation d'écho et rendu écran 30 FPS |

---

## Matériel & brochage

- **MCU** : ESP32-S3-DevKitC-1 **N16R8** (16 Mo Flash QIO, 8 Mo PSRAM Octal)
- **Écran** : TFT IPS 1.9" **ST7789** 170×320 SPI (monté en paysage `320×170`)
- **Micro** : MEMS I2S **INMP441** (alimenté en **3.3 V**, broche `L/R` à `GND`)
- **Audio** : Amplificateur I2S **MAX98357A** + haut-parleur (alimenté en **5 V**, broche `SD` à `5 V` pour le mode *Left-only*)

Brochage défini dans [`include/config/Pins.hpp`](include/config/Pins.hpp) :

| Périphérique | Signal | GPIO |
| :--- | :--- | :---: |
| **Écran ST7789 (SPI)** | `SDA` (MOSI) | `1` |
| **Écran ST7789 (SPI)** | `BLK` (rétroéclairage PWM) | `2` |
| **Écran ST7789 (SPI)** | `SCL` (SCLK) | `4` |
| **Écran ST7789 (SPI)** | `RES` | `40` |
| **Écran ST7789 (SPI)** | `DC` | `41` |
| **Écran ST7789 (SPI)** | `CS` | `42` |
| **Audio I2S Full-Duplex** | `SD` (INMP441, entrée RX) | `5` |
| **Audio I2S Full-Duplex** | `BCLK` (MAX98357A) + `SCK` (INMP441) | `6` |
| **Audio I2S Full-Duplex** | `LRC` (MAX98357A) + `WS` (INMP441) | `7` |
| **Audio I2S Full-Duplex** | `DIN` (MAX98357A, sortie TX) | `15` |

---

## Compilation & Flash (PlatformIO)

1. **Créer `include/config/Secrets.hpp`** *(ignoré par Git)* :

```cpp
#pragma once
#include <string>

inline const char* ssid = "MON_WIFI";
inline const char* password = "MON_MOT_DE_PASSE";
inline const char* websocketKey = "MA_CLE_WS";
inline const std::string apiKeys[] = {
    "MA_CLE_API_HTTP"
};
```

2. **Compiler, flasher et suivre les logs** :

```bash
# Compiler le firmware
pio run

# Flasher sur l'ESP32-S3
pio run -t upload

# Ouvrir le moniteur série (115200 bauds)
pio device monitor

# Mettre à jour compile_commands.json (clangd / IDE)
pio run -t compiledb
```

---

## Pistes d'évolution

- Intégration de servomoteurs / mouvements mécaniques (tête / bras) sur les GPIO libres.
- Conception d'un PCB carte mère dédié pour remplacer le câblage prototype.
- Réaction faciale automatique selon les états Pipecat (`STATE` : écoute, réflexion, parole).
