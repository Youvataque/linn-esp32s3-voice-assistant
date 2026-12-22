# Manuel de référence — ESP32-S3-DevKitC-1 (N16R8)

Guide de brochage complet pour la carte **ESP32-S3-DevKitC-1** équipée du module **ESP32-S3-WROOM-1-N16R8** (**16 Mo Flash Quad SPI**, **8 Mo PSRAM Octal SPI**), annoté avec l'affectation actuelle du robot **Linn** (`include/config/Pins.hpp`).

> Référence officielle Espressif : [ESP32-S3-DevKitC-1 User Guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide.html)

---

## 1. Vue physique de la carte (antenne en haut, USB en bas)

```text
                        ┌─────────────────────────────┐
                        │     Antenne Wi-Fi / BLE     │
                        │    ESP32-S3-WROOM-1-N16R8   │
                        ├─────────────────────────────┤
   Alim 3.3V        3V3 │ 1                        1  │ G     Masse
   Alim 3.3V        3V3 │ 2                        2  │ TX    GPIO43 (UART0 TX)
   Reset (EN)       RST │ 3                        3  │ RX    GPIO44 (UART0 RX)
   [Linn: Ecran SCL]  4 │ 4                        4  │ 1     [Linn: Ecran SDA]
   [Linn: I2S DIN]    5 │ 5                        5  │ 2     [Linn: Ecran BLK]
   [Linn: I2S BCLK]   6 │ 6                        6  │ 42    [Linn: Ecran CS]
   [Linn: I2S WS]     7 │ 7                        7  │ 41    [Linn: Ecran DC]
   [Linn: I2S DOUT]  15 │ 8                        8  │ 40    [Linn: Ecran RES]
   Libre             16 │ 9                        9  │ 39    Libre (JTAG MTCK)
   Libre             17 │ 10                      10  │ 38    Libre / LED RGB (v1.1)
   Libre             18 │ 11                      11  │ 37    🚫 PSRAM INTERDIT
   Libre (ADC1)       8 │ 12                      12  │ 36    🚫 PSRAM INTERDIT
   ⚠️ Strapping       3 │ 13                      13  │ 35    🚫 PSRAM INTERDIT
   ⚠️ Strapping      46 │ 14                      14  │ 0     ⚠️ Strapping (BOOT)
   Libre (ADC1)       9 │ 15                      15  │ 45    ⚠️ Strapping (VDD_SPI)
   Libre (ADC1/SPI)  10 │ 16                      16  │ 48    LED RGB (v1.0) / Libre
   Libre (SPI MOSI)  11 │ 17                      17  │ 47    Libre
   Libre (SPI CLK)   12 │ 18                      18  │ 21    Libre (RTC)
   Libre (SPI MISO)  13 │ 19                      19  │ 20    USB D+ (OTG natif)
   Libre (SPI WP)    14 │ 20                      20  │ 19    USB D- (OTG natif)
   Alim 5V (VBUS)    5V │ 21                      21  │ G     Masse
   Masse              G │ 22                      22  │ G     Masse
                        │     [USB]        [UART]     │
                        └─────────────────────────────┘
                         Header J1          Header J3
                          (Gauche)           (Droite)
```

---

## 2. Tableau détaillé — Header J1 (côté gauche)

| # | Pin | Type | Fonctions matérielles | Statut sur Linn | Notes pratiques |
|:-:|:---:|:----:|-----------------------|-----------------|-----------------|
| 1 | `3V3` | Alim | Sortie régulée 3.3 V | Utilisé (écran, micro) | ~500 mA max au total via le régulateur |
| 2 | `3V3` | Alim | Sortie régulée 3.3 V | Disponible | Relié au même rail 3.3 V que la pin 1 |
| 3 | `RST` | Entrée | `CHIP_PU` (Reset actif bas) | Système | Bouton `RST` sur la carte |
| 4 | `GPIO4` | I/O | `ADC1_CH3`, `TOUCH4`, `RTC_GPIO4` | **Linn : `SCREEN_SCL`** | Horloge SPI de l'écran ST7789 |
| 5 | `GPIO5` | I/O | `ADC1_CH4`, `TOUCH5`, `RTC_GPIO5` | **Linn : `I2S_DIN`** | Données micro INMP441 (`SD`) → ESP32 |
| 6 | `GPIO6` | I/O | `ADC1_CH5`, `TOUCH6`, `RTC_GPIO6` | **Linn : `I2S_BCLK`** | Horloge BCLK/SCK partagée (MAX98357A + INMP441) |
| 7 | `GPIO7` | I/O | `ADC1_CH6`, `TOUCH7`, `RTC_GPIO7` | **Linn : `I2S_WS`** | Horloge LRC/WS partagée (MAX98357A + INMP441) |
| 8 | `GPIO15` | I/O | `ADC2_CH4`, `RTC_GPIO15`, `XTAL_32K_P` | **Linn : `I2S_DOUT`** | Données audio ESP32 → MAX98357A (`DIN`) |
| 9 | `GPIO16` | I/O | `ADC2_CH5`, `RTC_GPIO16`, `XTAL_32K_N` | Libre | Bon GPIO général / PWM |
| 10 | `GPIO17` | I/O | `ADC2_CH6`, `RTC_GPIO17`, `U1TXD` | Libre | Bon GPIO général / PWM / UART1 |
| 11 | `GPIO18` | I/O | `ADC2_CH7`, `RTC_GPIO18`, `U1RXD` | Libre | Bon GPIO général / PWM / UART1 |
| 12 | `GPIO8` | I/O | `ADC1_CH7`, `TOUCH8`, `RTC_GPIO8` | Libre | Très bon GPIO général / PWM / ADC1 |
| 13 | `GPIO3` | I/O | `ADC1_CH2`, `TOUCH3`, `RTC_GPIO3` | ⚠️ Strapping | Sélection source JTAG au boot (utilisable avec précaution) |
| 14 | `GPIO46` | I/O | Strapping (`LOG` / boot) | ⚠️ Strapping | Pull-down interne ; ne pas tirer à 3.3 V au démarrage |
| 15 | `GPIO9` | I/O | `ADC1_CH8`, `TOUCH9`, `RTC_GPIO9`, `FSPIHD` | Libre | Très bon GPIO général / PWM / ADC1 |
| 16 | `GPIO10` | I/O | `ADC1_CH9`, `TOUCH10`, `RTC_GPIO10`, `FSPICS0` | Libre | Très bon GPIO général / PWM / ADC1 / SPI2 CS |
| 17 | `GPIO11` | I/O | `ADC2_CH0`, `TOUCH11`, `RTC_GPIO11`, `FSPID` | Libre | Bon GPIO général / PWM / SPI2 MOSI |
| 18 | `GPIO12` | I/O | `ADC2_CH1`, `TOUCH12`, `RTC_GPIO12`, `FSPICLK` | Libre | Bon GPIO général / PWM / SPI2 CLK |
| 19 | `GPIO13` | I/O | `ADC2_CH2`, `TOUCH13`, `RTC_GPIO13`, `FSPIQ` | Libre | Bon GPIO général / PWM / SPI2 MISO |
| 20 | `GPIO14` | I/O | `ADC2_CH3`, `TOUCH14`, `RTC_GPIO14`, `FSPIWP` | Libre | Bon GPIO général / PWM |
| 21 | `5V` | Alim | 5 V USB (`VBUS`) | Utilisé (MAX98357A) | Alimente le DAC/ampli audio (ne jamais envoyer sur un GPIO !) |
| 22 | `G` | Masse | `GND` | Commun | Masse commune à tous les composants |

---

## 3. Tableau détaillé — Header J3 (côté droit)

| # | Pin | Type | Fonctions matérielles | Statut sur Linn | Notes pratiques |
|:-:|:---:|:----:|-----------------------|-----------------|-----------------|
| 1 | `G` | Masse | `GND` | Commun | Masse commune |
| 2 | `TX` | I/O | `GPIO43` (`U0TXD`) | Série / Flash | Relié au pont USB-UART (moniteur série & flash) |
| 3 | `RX` | I/O | `GPIO44` (`U0RXD`) | Série / Flash | Relié au pont USB-UART (moniteur série & flash) |
| 4 | `GPIO1` | I/O | `ADC1_CH0`, `TOUCH1`, `RTC_GPIO1` | **Linn : `SCREEN_SDA`** | Données SPI MOSI de l'écran ST7789 |
| 5 | `GPIO2` | I/O | `ADC1_CH1`, `TOUCH2`, `RTC_GPIO2` | **Linn : `SCREEN_BLK`** | Rétroéclairage PWM de l'écran ST7789 |
| 6 | `GPIO42` | I/O | `MTMS` (JTAG) | **Linn : `SCREEN_CS`** | Chip Select de l'écran ST7789 |
| 7 | `GPIO41` | I/O | `MTDI` (JTAG) | **Linn : `SCREEN_DC`** | Data/Command de l'écran ST7789 |
| 8 | `GPIO40` | I/O | `MTDO` (JTAG) | **Linn : `SCREEN_RES`** | Reset matériel de l'écran ST7789 |
| 9 | `GPIO39` | I/O | `MTCK` (JTAG) | Libre | Bon GPIO général si pas de débogage JTAG externe |
| 10 | `GPIO38` | I/O | GPIO / LED RGB (DevKitC-1 **v1.1**) | Libre (ou LED RGB) | Souvent relié à la LED WS2812 sur les révisions v1.1 |
| 11 | `GPIO37` | **INTERDIT** | **Bus Octal PSRAM interne (`SPIDQS`)** | 🚫 **NE PAS UTILISER** | Câblé en interne à la PSRAM 8 Mo sur N16R8 |
| 12 | `GPIO36` | **INTERDIT** | **Bus Octal PSRAM interne (`SPIIO7`)** | 🚫 **NE PAS UTILISER** | Câblé en interne à la PSRAM 8 Mo sur N16R8 |
| 13 | `GPIO35` | **INTERDIT** | **Bus Octal PSRAM interne (`SPIIO6`)** | 🚫 **NE PAS UTILISER** | Câblé en interne à la PSRAM 8 Mo sur N16R8 |
| 14 | `GPIO0` | I/O | `RTC_GPIO0`, bouton `BOOT` | ⚠️ Strapping | Pull-up interne ; tiré à `GND` au boot = mode téléchargement |
| 15 | `GPIO45` | I/O | Strapping (`VDD_SPI`) | ⚠️ Strapping | Pull-down interne ; si HIGH au boot, passe la Flash en 1.8 V (ne boot plus !) |
| 16 | `GPIO48` | I/O | LED RGB WS2812 (DevKitC-1 **v1.0**) | LED RGB / Libre | Relié à la LED adressable intégrée sur v1.0 |
| 17 | `GPIO47` | I/O | GPIO standard | Libre | Bon GPIO général / PWM |
| 18 | `GPIO21` | I/O | `RTC_GPIO21` | Libre | Bon GPIO général / PWM / I2C |
| 19 | `GPIO20` | I/O | `USB_D+`, `ADC2_CH9`, `RTC_GPIO20` | Port `USB` natif | Laisser libre pour garder le port USB OTG fonctionnel |
| 20 | `GPIO19` | I/O | `USB_D-`, `ADC2_CH8`, `RTC_GPIO19` | Port `USB` natif | Laisser libre pour garder le port USB OTG fonctionnel |
| 21 | `G` | Masse | `GND` | Commun | Masse commune |
| 22 | `G` | Masse | `GND` | Commun | Masse commune |

---

## 4. Règles d'or de l'ESP32-S3 N16R8

1. **🚫 Pins strictement interdites sur N16R8 : `GPIO 35`, `GPIO 36`, `GPIO 37`**
   - Même si elles sont présentes sur le connecteur `J3`, elles sont utilisées en interne par les **8 Mo d'Octal PSRAM** (indispensables à Linn pour l'écran LovyanGFX, ESP-AFE et TFLite Micro). Y brancher quoi que ce soit fait planter ou empêche le boot.
   - *(Les `GPIO 26` à `32` sont également pris par la Flash interne et ne sont pas sortis sur les headers.)*

2. **⚠️ Pins de strapping (état lu au démarrage) : `GPIO 0`, `GPIO 3`, `GPIO 45`, `GPIO 46`**
   - Évite de brancher des capteurs, moteurs ou pull-up/pull-down externes dessus (en particulier `GPIO 45` qui change la tension de la Flash et `GPIO 0` qui bloque en mode flash).

3. **⚡ Niveaux logiques : 3.3 V uniquement**
   - Les GPIO de l'ESP32-S3 **ne sont pas tolérants au 5 V**. La broche `5V` sert uniquement à alimenter des périphériques 5 V (comme l'ampli MAX98357A ou des servos avec alimentation adaptée).

4. **📶 `ADC1` vs `ADC2` avec le Wi-Fi**
   - **`ADC1` (`GPIO 1` à `10`)** : utilisable tout le temps, même avec le Wi-Fi actif (idéal pour lire une tension batterie ou un capteur analogique).
   - **`ADC2` (`GPIO 11` à `20`)** : **indisponible** quand le Wi-Fi tourne (mais parfaitement utilisable en numérique : PWM, I2S, SPI, I2C, GPIO).

5. **🔌 Les deux ports USB-C en bas de la carte**
   - **Port `UART` (à droite)** : relié au pont série sur `GPIO 43`/`44`. C'est le port à utiliser pour **flasher et lire `Serial.printf`** (`cu.usbmodem5D...`).
   - **Port `USB` (à gauche)** : USB OTG natif sur `GPIO 19`/`20` (JTAG / USB HID / CDC).

6. **🔀 GPIO Matrix (souplesse totale)**
   - Contrairement à un Arduino classique, l'ESP32-S3 permet de router **I2C, SPI, I2S, UART et PWM (LEDC / MCPWM)** sur presque n'importe quel GPIO libre.

---

## 5. GPIO encore 100 % libres et sûrs sur Linn (ex. futurs moteurs / capteurs)

- **Meilleurs choix sans aucune contrainte** : `GPIO 8`, `GPIO 9`, `GPIO 10`, `GPIO 11`, `GPIO 12`, `GPIO 13`, `GPIO 14`, `GPIO 16`, `GPIO 17`, `GPIO 18`, `GPIO 21`, `GPIO 39`, `GPIO 47`.
- **Si besoin de lecture analogique (ADC1 compatible Wi-Fi)** : `GPIO 8`, `GPIO 9`, `GPIO 10`.
- **Si besoin d'un bus I2C pour un driver de servos (ex. PCA9685) ou capteur** : par exemple `SDA = GPIO 16`, `SCL = GPIO 17` (ou `GPIO 8`/`9`, `GPIO 11`/`12`, etc.).
