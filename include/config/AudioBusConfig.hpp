#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>
#include "config/Pins.hpp"

////////////////////////////////////////////////////////////////////////////////
// Bus matériel I2S unique full-duplex (ESP-IDF natif, 16 kHz 32-bit mono Left)
// partagé entre le DAC MAX98357A (TX maître) et le micro INMP441 (RX esclave).
struct AudioBus {
    i2s_chan_handle_t txChan = nullptr;
    i2s_chan_handle_t rxChan = nullptr;

    ////////////////////////////////////////////////////////////////////////////
    // Alloue TX+RX sur I2S0, initialise les deux canaux avant activation avec
    // la macro ESP-IDF officielle (bclk_div=8 requis pour RX esclave).
    bool begin() {
        i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        chanCfg.auto_clear = true;

        esp_err_t err = i2s_new_channel(&chanCfg, &txChan, &rxChan);
        if (err != ESP_OK) {
            Serial.printf("[AudioBus] i2s_new_channel failed: %s\n", esp_err_to_name(err));
            return false;
        }

        i2s_std_config_t stdCfg{};
        stdCfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
        stdCfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_MONO
        );
        stdCfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
        stdCfg.gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = static_cast<gpio_num_t>(Pins::I2S_BCLK),
            .ws   = static_cast<gpio_num_t>(Pins::I2S_WS),
            .dout = static_cast<gpio_num_t>(Pins::I2S_DOUT),
            .din  = static_cast<gpio_num_t>(Pins::I2S_DIN),
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        };

        err = i2s_channel_init_std_mode(txChan, &stdCfg);
        if (err != ESP_OK) {
            Serial.printf("[AudioBus] TX init failed: %s\n", esp_err_to_name(err));
            return false;
        }

        err = i2s_channel_init_std_mode(rxChan, &stdCfg);
        if (err != ESP_OK) {
            Serial.printf("[AudioBus] RX init failed: %s\n", esp_err_to_name(err));
            return false;
        }

        err = i2s_channel_enable(txChan);
        if (err != ESP_OK) {
            Serial.printf("[AudioBus] TX enable failed: %s\n", esp_err_to_name(err));
            return false;
        }

        err = i2s_channel_enable(rxChan);
        if (err != ESP_OK) {
            Serial.printf("[AudioBus] RX enable failed: %s\n", esp_err_to_name(err));
            return false;
        }

        Serial.println("[AudioBus] Full-duplex I2S ready");
        return true;
    }
};
