#pragma once

#include "assets/Emotion.hpp"
#include "assets/PipecatActionType.hpp"
#include "services/primitive/AdpcmService.hpp"
#include "services/primitive/FaceService.hpp"
#include "services/primitive/TailscaleService.hpp"
#include "services/primitive/WsService.hpp"
#include "workers/SpeakerWorker.hpp"
#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <cstdint>


////////////////////////////////////////////////////////////////////////////////
// Service métier WebSocket dédié au protocole Pipecat (réception PCM audio
// vers SpeakerWorker et dispatch des messages JSON de contrôle via Tailscale).
class PipecatWsService: public WsService {
private:
    static constexpr const char *PIPECAT_HOST = "mathys-ia.tail19fd2a.ts.net";
    static constexpr uint16_t PIPECAT_PORT = 7863;
    static constexpr const char *PIPECAT_PATH = "/ws-robot/";

    SpeakerWorker& _speaker;
    FaceService& _face;
    TailscaleService& _tailscale;

public:

    ////////////////////////////////////////////////////////////////////////////
    // Retourne le nom d'hôte MagicDNS Tailscale du serveur Pipecat cible.
    static constexpr const char *targetHost() {
        return PIPECAT_HOST;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Initialise PipecatWsService avec WebSocket, Speaker, Face et Tailscale.
    PipecatWsService(
        WebSocketsClient& wsClient,
        SpeakerWorker& speaker,
        FaceService& face,
        TailscaleService& tailscale
    ): WsService(wsClient), _speaker(speaker), _face(face), _tailscale(tailscale) {}

    ////////////////////////////////////////////////////////////////////////////
    // Prépare le client WebSocket (l'IP 100.x.y.z est résolue via MagicDNS
    // Tailscale lors de chaque appel à connect()).
    void begin() {
        WsService::begin(PIPECAT_HOST, PIPECAT_PORT, PIPECAT_PATH);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Résout l'hôte MagicDNS Pipecat, s'assure que le tunnel WireGuard est
    // ouvert, rallume l'écran et lance la connexion WebSocket Pipecat.
    void connect() {
        String peerIp = _tailscale.resolveHost(PIPECAT_HOST);
        if (peerIp.isEmpty()) {
            Serial.printf("[Pipecat] Cannot resolve %s (Tailscale not ready)\n", PIPECAT_HOST);
            return;
        }

        _face.wakeUp(false);
        if (!_tailscale.ensurePeerTunnel(PIPECAT_HOST, 5000)) {
            Serial.printf("[Pipecat] WireGuard handshake timeout for %s (%s)\n", PIPECAT_HOST, peerIp.c_str());
        }
        _tailscale.logPeerPath(PIPECAT_HOST);

        Serial.printf("[Pipecat] Connecting to %s (%s:%u)\n", PIPECAT_HOST, peerIp.c_str(), PIPECAT_PORT);
        WsService::begin(peerIp.c_str(), PIPECAT_PORT, PIPECAT_PATH);
        WsService::connect();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Réveille le visage en mode neutre et bloque l'extinction pendant l'appel.
    void onConnected() override {
        _face.wakeUp(true);
        _face.setDefaultEmotion(Emotion::Neutral, 0);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Passe le visage en veille, lance le timer d'extinction (10 min) et coupe
    // la session WebSocket pour repasser automatiquement en écoute wakeword.
    void onDisconnected() override {
        _face.setDefaultEmotion(Emotion::Sleeping, FaceService::DEFAULT_REVERT_DELAY_MS);
        _face.startIdlePowerOff();
        WsService::disconnect();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Décode les trames binaires IMA ADPCM reçues de Pipecat en PCM 16-bit
    // par lots et les pousse dans la file du haut-parleur.
    void onBinReceived(const uint8_t *payload, size_t size) override {
        AdpcmService::decodeStream(payload, size, [this](const int16_t *pcm, size_t count) {
            _speaker.playSound(pcm, count);
        });
    }

    ////////////////////////////////////////////////////////////////////////////
    // Parse les messages JSON de contrôle Pipecat et exécute l'action associée
    // (clear_audio, hangup, idle_timeout, emotion, etc.).
    void onTextReceived(const char *message, size_t size) override {
        JsonDocument doc;

        if (deserializeJson(doc, message, size)) return ;
        PipecatActionType type;

        if (!findPipecatActionType(doc["type"].as<const char*>(), type)) return ;

        switch (type) {
            case PipecatActionType::STATE:
                break;
            case PipecatActionType::TRANSCRIPT:
                break;
            case PipecatActionType::CLEAR_AUDIO:
                _speaker.clearAudio();
                break;
            case PipecatActionType::HANGUP:
                break;
            case PipecatActionType::IDLE_TIMEOUT:
                disconnect();
                break;
            case PipecatActionType::EMOTION:
                {
                    Emotion emotion;
                    if (!findEmotionItem(doc["name"].as<const char*>(), emotion)) break;
                    _face.setEmotion(emotion);
                }
                break;
        }
    }
};
