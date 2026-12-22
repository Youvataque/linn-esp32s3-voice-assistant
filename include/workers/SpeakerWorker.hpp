#pragma once

#include "services/primitive/SpeakerService.hpp"
#include "types/AudioChunk.hpp"
#include <Arduino.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

////////////////////////////////////////////////////////////////////////////////
// Worker FreeRTOS gérant la lecture audio asynchrone sur Core 1 avec jitter
// buffer (5G/VPN), fondu anti-ploc et file de référence AEC.
class SpeakerWorker {
private:
    static constexpr UBaseType_t PLAY_QUEUE_DEPTH = 192;
    static constexpr UBaseType_t JITTER_PREFILL_CHUNKS = 8;
    static constexpr uint32_t PREFILL_FLUSH_MS = 130;
    static constexpr size_t FADE_SAMPLES = 32;

    SpeakerService& _speaker;
    TaskHandle_t _taskHandle = nullptr;
    QueueHandle_t _queue = nullptr;
    QueueHandle_t _afeQueue = nullptr;
    AudioChunk _pendingChunk{};

    ////////////////////////////////////////////////////////////////////////////
    // Applique le volume au bloc joué et l'empile sans blocage dans _afeQueue
    // en maintenant une fenêtre glissante de référence (~3 blocs) pour l'AEC.
    void pushRefChunk(AudioChunk& chunk) {
        AudioChunk trash{};
        if (uxQueueMessagesWaiting(_afeQueue) >= 4) {
            xQueueReceive(_afeQueue, &trash, 0);
        }

        float volume = _speaker.getVolume();
        for (auto& sample: chunk.samples) {
            sample = static_cast<int16_t>(sample * volume);
        }
        xQueueSend(_afeQueue, &chunk, 0);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Applique une rampe d'entrée de 2 ms pour supprimer tout clic de reprise.
    static void applyFadeIn(AudioChunk& chunk) {
        size_t n = std::min(FADE_SAMPLES, chunk.size);
        for (size_t i = 0; i < n; i++) {
            chunk.samples[i] = static_cast<int16_t>(
                (static_cast<int32_t>(chunk.samples[i]) * static_cast<int32_t>(i))
                / static_cast<int32_t>(n)
            );
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Construit un bloc de silence débutant par une rampe de sortie de 2 ms
    // depuis lastSample vers 0 pour éviter tout "ploc" sur coupure réseau.
    static void buildFadeOut(AudioChunk& chunk, int16_t lastSample) {
        memset(chunk.samples, 0, sizeof(chunk.samples));
        chunk.size = CHUNK_SIZE;
        if (lastSample == 0) return;

        for (size_t i = 0; i < FADE_SAMPLES; i++) {
            int32_t rem = static_cast<int32_t>(FADE_SAMPLES - 1 - i);
            chunk.samples[i] = static_cast<int16_t>(
                (static_cast<int32_t>(lastSample) * rem) / static_cast<int32_t>(FADE_SAMPLES)
            );
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS redirigeant l'exécution vers run().
    static void taskEntry(void *param) {
        static_cast<SpeakerWorker *>(param)->run();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie dépilant les AudioChunk avec pré-buffering anti-jitter
    // (~80 ms) et fondu doux anti-ploc en cas de file vide.
    void run() {
        AudioChunk empty{};
        empty.size = CHUNK_SIZE;
        bool playing = false;
        int16_t lastSample = 0;
        uint32_t waitStartMs = 0;

        while (true) {
            if (!playing) {
                UBaseType_t queued = uxQueueMessagesWaiting(_queue);
                if (queued == 0) {
                    waitStartMs = 0;
                    _speaker.playSound(empty.samples, empty.size);
                    pushRefChunk(empty);
                    continue;
                }

                if (queued < JITTER_PREFILL_CHUNKS) {
                    uint32_t now = millis();
                    if (waitStartMs == 0) waitStartMs = now;
                    if ((now - waitStartMs) < PREFILL_FLUSH_MS) {
                        _speaker.playSound(empty.samples, empty.size);
                        pushRefChunk(empty);
                        continue;
                    }
                }

                AudioChunk chunk{};
                if (xQueueReceive(_queue, &chunk, 0) == pdTRUE) {
                    applyFadeIn(chunk);
                    _speaker.playSound(chunk.samples, chunk.size);
                    lastSample = chunk.samples[chunk.size - 1];
                    pushRefChunk(chunk);
                    playing = true;
                    waitStartMs = 0;
                }
                continue;
            }

            AudioChunk chunk{};
            if (xQueueReceive(_queue, &chunk, 0) == pdTRUE) {
                _speaker.playSound(chunk.samples, chunk.size);
                lastSample = chunk.samples[chunk.size - 1];
                pushRefChunk(chunk);
            } else {
                AudioChunk fadeOut{};
                buildFadeOut(fadeOut, lastSample);
                _speaker.playSound(fadeOut.samples, fadeOut.size);
                pushRefChunk(fadeOut);
                lastSample = 0;
                playing = false;
                waitStartMs = 0;
            }
        }
    }

public:

    ////////////////////////////////////////////////////////////////////////////
    // Initialise SpeakerWorker avec une référence vers SpeakerService.
    SpeakerWorker(SpeakerService& speaker): _speaker(speaker) {}

    ////////////////////////////////////////////////////////////////////////////
    // Crée les Queues audio (32 blocs) et référence AFE (8 blocs) en PSRAM
    // puis lance la tâche FreeRTOS sur le Core 1.
    void start() {
        if (_taskHandle != nullptr) return ;

        _queue = xQueueCreateWithCaps(
            PLAY_QUEUE_DEPTH,
            sizeof(AudioChunk),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
        _afeQueue = xQueueCreateWithCaps(
            8,
            sizeof(AudioChunk),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );

        xTaskCreatePinnedToCoreWithCaps(
            taskEntry,
            "Speaker",
            4096,
            this,
            2,
            &_taskHandle,
            1,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
    }

    ////////////////////////////////////////////////////////////////////////////
    // Accumule un tampon PCM 16-bit en blocs exacts de 256 samples (sans bloc
    // partiel) et les empile dans la Queue FreeRTOS du haut-parleur.
    void playSound(const int16_t *buffer, size_t size) {
        if (_queue == nullptr || buffer == nullptr || size == 0) return ;

        size_t offset = 0;
        while (offset < size) {
            size_t space = CHUNK_SIZE - _pendingChunk.size;
            size_t toCopy = std::min(space, size - offset);
            memcpy(
                &_pendingChunk.samples[_pendingChunk.size],
                &buffer[offset],
                toCopy * sizeof(int16_t)
            );
            _pendingChunk.size += toCopy;
            offset += toCopy;

            if (_pendingChunk.size == CHUNK_SIZE) {
                xQueueSend(_queue, &_pendingChunk, portMAX_DELAY);
                _pendingChunk.size = 0;
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Vide immédiatement la Queue audio et le bloc en cours d'accumulation.
    void clearAudio() {
        if (_queue == nullptr) return ;

        _pendingChunk.size = 0;
        xQueueReset(_queue);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Met à jour le volume logiciel du haut-parleur via SpeakerService.
    bool setVolumeTo(float newVolume) {
        return _speaker.setVolumeTo(newVolume);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dépile un bloc de référence retardé depuis _afeQueue si au moins 2 blocs
    // sont en attente (retourne true si un bloc a été lu, false sinon).
    bool getSamples(AudioChunk& chunk) {
        if (_afeQueue == nullptr || uxQueueMessagesWaiting(_afeQueue) < 2) return false;

        if (xQueueReceive(_afeQueue, &chunk, 0)) {
            return true;
        }

        return false;
    }
};
