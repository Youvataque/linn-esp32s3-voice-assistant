#pragma once

#include "services/primitive/FaceService.hpp"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

////////////////////////////////////////////////////////////////////////////////
// Worker FreeRTOS exécutant la boucle d'animation écran (30 FPS) sur le Core 1
// à basse priorité pour ne jamais perturber les tâches audio I2S.
class FaceWorker {
private:
    FaceService& _face;
    TaskHandle_t _taskHandle = nullptr;

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS redirigeant l'exécution vers run().
    static void taskEntry(void *param) {
        static_cast<FaceWorker*>(param)->run();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie cadençant le visage animé de Linn à 30 FPS (période 33 ms)
    // avec resynchronisation si une frame dépasse le budget sous charge audio.
    void run() {
        constexpr TickType_t FRAME_PERIOD = pdMS_TO_TICKS(33);
        TickType_t lastWake = xTaskGetTickCount();

        while (true) {
            _face.update();
            if (!xTaskDelayUntil(&lastWake, FRAME_PERIOD)) {
                lastWake = xTaskGetTickCount();
                vTaskDelay(1);
            }
        }
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Initialise FaceWorker avec une référence vers FaceService.
    FaceWorker(FaceService& face): _face(face) {}

    ////////////////////////////////////////////////////////////////////////////
    // Démarre la tâche FreeRTOS d'animation faciale sur le Core 1 (priorité 1).
    void start() {
        if (_taskHandle != nullptr) return;

        xTaskCreatePinnedToCore(
            taskEntry,
            "Face",
            6144,
            this,
            1,
            &_taskHandle,
            1
        );
    }
};
