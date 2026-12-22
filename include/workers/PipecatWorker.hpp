#pragma once

#include "services/bridge/PipecatWsService.hpp"
#include "services/primitive/AdpcmService.hpp"
#include "services/primitive/WakeWordService.hpp"
#include "types/AudioChunk.hpp"
#include "workers/MicWorker.hpp"
#include <cstdint>
#include <cstring>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

////////////////////////////////////////////////////////////////////////////////
// Worker FreeRTOS (Core 0) aiguillant le flux micro propre entre le wakeword
// en veille et le streaming WebSocket Pipecat par paquets de 64 ms.
class PipecatWorker {
private:
    static constexpr size_t TX_BATCH_CHUNKS = 4;
    static constexpr size_t TX_BATCH_SAMPLES = CHUNK_SIZE * TX_BATCH_CHUNKS;

    PipecatWsService& _wsClient;
    MicWorker& _mic;
    WakeWordService& _wakeWord;
    TaskHandle_t _taskHandle = nullptr;
    bool _wasActive = false;

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS redirigeant l'exécution vers run().
    static void taskEntry(void *param) {
        reinterpret_cast<PipecatWorker*>(param)->run();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie gérant le WebSocket Pipecat (trames IMA ADPCM de 64 ms)
    // et la détection locale du mot de réveil "ok linn" pendant la veille.
    void run() {
        int16_t txBatch[TX_BATCH_SAMPLES];
        uint8_t adpcmBuf[AdpcmService::encodedSize(TX_BATCH_SAMPLES)];
        size_t txSamples = 0;
        int32_t adpcmStep = 0;

        while (true) {
            _wsClient.loop();

            AudioChunk audio;

            if (_wsClient.isConnected()) {
                _wasActive = true;
                while (_mic.listen(audio)) {
                    memcpy(&txBatch[txSamples], audio.samples, audio.size * sizeof(int16_t));
                    txSamples += audio.size;

                    if (txSamples >= TX_BATCH_SAMPLES) {
                        size_t encodedBytes = AdpcmService::encode(
                            txBatch,
                            txSamples,
                            adpcmBuf,
                            sizeof(adpcmBuf),
                            adpcmStep
                        );
                        if (encodedBytes > 0) {
                            _wsClient.sendBin(adpcmBuf, encodedBytes);
                        }
                        txSamples = 0;
                    }
                }
            } else if (!_wsClient.isActive()) {
                txSamples = 0;
                adpcmStep = 0;
                if (_wasActive) {
                    _wasActive = false;
                    _wakeWord.reset();
                }

                if (_mic.listen(audio)) {
                    if (_wakeWord.detect(audio.samples, audio.size)) {
                        Serial.println("[WakeWord] 'ok linn' detected!");
                        _wakeWord.reset();
                        _mic.clear();
                        _wsClient.connect();
                        _wasActive = true;
                    }
                }
            } else {
                txSamples = 0;
                adpcmStep = 0;
                _wasActive = true;
                _mic.clear();
            }

            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }

public:

    ////////////////////////////////////////////////////////////////////////////
    // Initialise PipecatWorker avec PipecatWsService, MicWorker et WakeWord.
    PipecatWorker(
        PipecatWsService& wsClient,
        MicWorker& mic,
        WakeWordService& wakeWord
    ): _wsClient(wsClient), _mic(mic), _wakeWord(wakeWord) {}

    ////////////////////////////////////////////////////////////////////////////
    // Lance la tâche FreeRTOS Pipecat sur le Core 0 (stack 8192, priorité 2).
    void start() {
        if (_taskHandle != nullptr) return ;

        xTaskCreatePinnedToCoreWithCaps(
            taskEntry,
            "Pipecat",
            8192,
            this,
            2,
            &_taskHandle,
            0,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
    }
};
