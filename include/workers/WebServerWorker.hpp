#pragma once

#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "WebServer.h"

////////////////////////////////////////////////////////////////////////////////
// Worker FreeRTOS exécutant le traitement des requêtes HTTP du WebServer
// dans une tâche dédiée épinglée sur le Core 0.
class WebServerWorker {
private:

    WebServer& _srv;
    TaskHandle_t _taskHandle = nullptr;

    ////////////////////////////////////////////////////////////////////////////
    // Point d'entrée statique FreeRTOS redirigeant l'exécution vers run().
    static void taskEntry(void *param) {
        static_cast<WebServerWorker*>(param)->run();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle infinie traitant les clients HTTP avec une courte pause (2 ms).
    void run() {
        while (true) {
            _srv.handleClient();
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }

public:

    ////////////////////////////////////////////////////////////////////////////
    // Initialise WebServerWorker avec une référence vers l'instance WebServer.
    WebServerWorker(WebServer& srv): _srv(srv) {}

    ////////////////////////////////////////////////////////////////////////////
    // Démarre la tâche FreeRTOS du serveur HTTP sur le Core 0 si inactive.
    void start() {
        if (_taskHandle != nullptr) return ;

        xTaskCreatePinnedToCoreWithCaps(
            taskEntry,
            "WebServer",
            8192,
            this,
            1,
            &_taskHandle,
            0,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
    }
};
