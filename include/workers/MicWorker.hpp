#pragma once

#include "services/primitive/AfeService.hpp"
#include "services/primitive/MicService.hpp"
#include "types/AudioChunk.hpp"
#include "workers/SpeakerWorker.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

////////////////////////////////////////////////////////////////////////////////
// Worker FreeRTOS gérant la capture micro, le filtrage AEC/NS via AfeService
// (tâches feed et fetch dédiées) et la file d'AudioChunk nettoyés sur Core 1.
class MicWorker {
private:
    MicService& _mic;
    AfeService& _afe;
    SpeakerWorker& _speaker;
    TaskHandle_t _feedTaskHandle = nullptr;
    TaskHandle_t _fetchTaskHandle = nullptr;
    QueueHandle_t _queue = nullptr;

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS de la tâche de capture / feed ESP-AFE.
    static void feedTaskEntry(void *param) {
        static_cast<MicWorker*>(param)->runFeed();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS de la tâche de récupération ESP-AFE.
    static void fetchTaskEntry(void *param) {
        static_cast<MicWorker*>(param)->runFetch();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Entrelace un bloc micro et un bloc référence HP au format [M, R, M, R].
    void interleave(const AudioChunk& mic, const AudioChunk& ref, int16_t *out) {
        for (size_t x = 0; x < CHUNK_SIZE; x++) {
            out[x * 2] = mic.samples[x];
            out[x * 2 + 1] = ref.samples[x];
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Découpe un tampon nettoyé (512 samples) en blocs AudioChunk de 256 et
    // les empile sans blocage dans la Queue de sortie.
    void pushCleanAudio(const int16_t *cleanTab, size_t count) {
        size_t nbChunks = count / CHUNK_SIZE;
        for (size_t x = 0; x < nbChunks; x++) {
            AudioChunk chunk{};
            chunk.size = CHUNK_SIZE;
            memcpy(chunk.samples, &cleanTab[x * CHUNK_SIZE], CHUNK_SIZE * sizeof(int16_t));
            xQueueSend(_queue, &chunk, 0);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie lisant le micro et la référence HP puis alimentant AFE.
    void runFeed() {
        int16_t feedTab[CHUNK_SIZE * 2];

        while (true) {
            AudioChunk micChunk{};
            AudioChunk speakerChunk{};
            micChunk.size = CHUNK_SIZE;
            speakerChunk.size = CHUNK_SIZE;

            _mic.listen(micChunk.samples, micChunk.size);
            _speaker.getSamples(speakerChunk);

            interleave(micChunk, speakerChunk, feedTab);
            _afe.feed(feedTab);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie récupérant les blocs filtrés d'ESP-AFE et les poussant
    // en continu dans la Queue de sortie.
    void runFetch() {
        int16_t cleanTab[CHUNK_SIZE * 2];

        while (true) {
            size_t count = _afe.fetch(cleanTab, CHUNK_SIZE * 2);
            if (count > 0) {
                pushCleanAudio(cleanTab, count);
            }
        }
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Initialise MicWorker avec MicService, AfeService et SpeakerWorker.
    MicWorker(MicService& mic, AfeService& afe, SpeakerWorker& speaker): _mic(mic), _afe(afe), _speaker(speaker) {}

    ////////////////////////////////////////////////////////////////////////////
    // Crée la Queue audio (16 blocs) et lance les tâches feed/fetch sur Core 1.
    void start() {
        if (_feedTaskHandle != nullptr) return ;

        _queue = xQueueCreateWithCaps(16, sizeof(AudioChunk), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

        xTaskCreatePinnedToCoreWithCaps(
            feedTaskEntry,
            "MicFeed",
            8192,
            this,
            2,
            &_feedTaskHandle,
            1,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );

        xTaskCreatePinnedToCoreWithCaps(
            fetchTaskEntry,
            "MicFetch",
            8192,
            this,
            2,
            &_fetchTaskHandle,
            1,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dépile un AudioChunk nettoyé depuis la Queue (retourne true si un bloc
    // était disponible, false sinon).
    bool listen(AudioChunk& chunk) {
        if (_queue == nullptr) return false;

        return xQueueReceive(_queue, &chunk, 0) == pdTRUE;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Vide les blocs audio en attente dans la Queue de sortie.
    void clear() {
        if (_queue == nullptr) return ;

        xQueueReset(_queue);
    }
};
