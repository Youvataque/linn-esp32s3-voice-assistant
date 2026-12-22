#pragma once
#include <cstdint>

namespace Pins {
    // Écran TFT SPI ST7789 320x170
    constexpr uint8_t SCREEN_SDA = 1;
    constexpr uint8_t SCREEN_BLK = 2;
    constexpr uint8_t SCREEN_SCL = 4;
    constexpr uint8_t SCREEN_RES = 40;
    constexpr uint8_t SCREEN_DC  = 41;
    constexpr uint8_t SCREEN_CS  = 42;

    // Bus I2S full-duplex partagé (horloges communes, données TX/RX séparées).
    constexpr uint8_t I2S_DIN  = 5;  // Séparé  : INMP441 SD (Micro -> ESP32)
    constexpr uint8_t I2S_BCLK = 6;  // Partagé : MAX98357A BCLK + INMP441 SCK
    constexpr uint8_t I2S_WS   = 7;  // Partagé : MAX98357A LRC + INMP441 WS
    constexpr uint8_t I2S_DOUT = 15; // Séparé  : MAX98357A DIN (ESP32 -> DAC)
}
