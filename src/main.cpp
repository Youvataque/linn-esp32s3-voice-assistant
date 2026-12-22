#include <Arduino.h>
#include <WebServer.h>
#include "WebSocketsClient.h"
#include "assets/Emotion.hpp"
#include "config/AudioBusConfig.hpp"
#include "config/Pins.hpp"
#include "config/ScreenConfig.hpp"
#include "controllers/FaceController.hpp"
#include "controllers/HealthController.hpp"
#include "controllers/SpeakerController.hpp"
#include "services/bridge/PipecatWsService.hpp"
#include "services/primitive/AfeService.hpp"
#include "services/primitive/FaceService.hpp"
#include "services/primitive/NetworkService.hpp"
#include "services/primitive/SpeakerService.hpp"
#include "services/primitive/TailscaleService.hpp"
#include "services/primitive/WebServerService.hpp"
#include "services/primitive/MicService.hpp"
#include "services/primitive/WakeWordService.hpp"
#include "workers/FaceWorker.hpp"
#include "workers/MicWorker.hpp"
#include "workers/PipecatWorker.hpp"
#include "workers/SpeakerWorker.hpp"
#include "workers/WebServerWorker.hpp"

//hardware
LinnDisplay display;
AudioBus audioBus;

// services
WebServer server(80);
WebSocketsClient wsClient;
FaceService face(display);
SpeakerService speaker(audioBus);
MicService mic(audioBus);
AfeService afeService;
WakeWordService wakeWord;
TailscaleService tailscale;


// workers
FaceWorker faceWorker(face);
WebServerWorker webServerWorker(server);
SpeakerWorker speakerWorker(speaker);
MicWorker micWorker(mic, afeService, speakerWorker);
// service obligatoirement après un worker
PipecatWsService pipecatWsService(wsClient, speakerWorker, face, tailscale);
// workers suite
PipecatWorker pipecatWorker(pipecatWsService, micWorker, wakeWord);

//controllers
HealthController healthController(server);
FaceController faceController(server, face);
SpeakerController speakerController(server, speakerWorker);



////////////////////////////////////////////////////////////////////////////////
// Point d'entrée exécuté une fois au démarrage de l'ESP32-S3 : initialise
// le matériel, le Wi-Fi, le serveur HTTP et démarre les workers FreeRTOS.
void setup() {
    Serial.begin(115200);
    face.begin();
    face.setDefaultEmotion(Emotion::Sleeping, FaceService::DEFAULT_REVERT_DELAY_MS);
    faceWorker.start();
    audioBus.begin();
    afeService.begin();
    afeService.printInfo();
    wakeWord.begin();
    NetworkService::begin();
    tailscale.begin(PipecatWsService::targetHost());
    WebServerService::begin(server, healthController, faceController, speakerController);

    // Lancement des workers
    webServerWorker.start();
    speakerWorker.start();
    micWorker.start();
    pipecatWsService.begin();
    pipecatWorker.start();
}

////////////////////////////////////////////////////////////////////////////////
// Boucle principale surveillant le Wi-Fi : en cas de décrochage, bascule entre
// principal et secours puis réattache Tailscale sur la nouvelle interface.
void loop() {
    if (NetworkService::reconnectIfNeeded()) {
        pipecatWsService.disconnect();
        tailscale.rebind();
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}
