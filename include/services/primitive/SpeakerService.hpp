#pragma once

#include "config/AudioBusConfig.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>

////////////////////////////////////////////////////////////////////////////////
// Service gérant la sortie audio I2S (MAX98357A) et le volume logiciel.
// Convertit les échantillons PCM 16-bit mono vers le format I2S 32-bit.
class SpeakerService {
private:
    std::atomic<float> _volume = 0.5f;
    AudioBus& _bus;

    ////////////////////////////////////////////////////////////////////////////
    // Applique le gain _volume sur chaque échantillon PCM 16-bit et le décale
    // sur les 16 bits de poids fort d'un tampon de sortie 32-bit.
    void _changeVolumeAndBit(int16_t *data, size_t size, int32_t *buffer, size_t bufferSize) {

        for (size_t x = 0; x < size && x < bufferSize; x++) {
            buffer[x] = static_cast<int32_t>((data[x] * _volume)) << 16;
        }
    }
public:
    ////////////////////////////////////////////////////////////////////////////
    // Initialise SpeakerService avec une référence vers le bus audio partagé.
    SpeakerService(AudioBus& bus): _bus(bus) {}

    ////////////////////////////////////////////////////////////////////////////
    // Met à jour le volume logiciel s'il est compris entre 0.0 et 1.0.
    // Retourne true si appliqué, false si la valeur est hors bornes.
    bool setVolumeTo(float newValue) {
        if (newValue < 0.0f || newValue > 1.0f) {
            return false;
        }
        _volume = newValue;
        return true;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Retourne la valeur actuelle du volume logiciel (entre 0.0 et 1.0).
    float getVolume() {
        return _volume;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Convertit un flux PCM 16-bit par lots de 256 échantillons et l'envoie
    // sur le canal TX I2S pour lecture sur le haut-parleur.
    void playSound(int16_t *data, size_t size) {
        if (_bus.txChan == nullptr) return;

        const size_t bufferSize = 256;
        int32_t convertedTab[256];

        size_t nbOfCellul = ((size + bufferSize - 1) / bufferSize);
        for (size_t x = 0; x < nbOfCellul; x++) {
            size_t itemSize = x < nbOfCellul - 1 ? bufferSize : size - bufferSize * x;
            _changeVolumeAndBit(&data[x * bufferSize], itemSize, convertedTab, bufferSize);

            const uint8_t *src = reinterpret_cast<const uint8_t *>(convertedTab);
            size_t totalBytes = itemSize * sizeof(int32_t);
            size_t totalWritten = 0;

            while (totalWritten < totalBytes) {
                size_t bytesWritten = 0;
                esp_err_t err = i2s_channel_write(
                    _bus.txChan,
                    src + totalWritten,
                    totalBytes - totalWritten,
                    &bytesWritten,
                    1000
                );
                if (err != ESP_OK || bytesWritten == 0) break;
                totalWritten += bytesWritten;
            }
        }
    }
};
