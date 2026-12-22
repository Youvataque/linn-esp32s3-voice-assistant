#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include "config/Secrets.hpp"

////////////////////////////////////////////////////////////////////////////////
// Service réseau chargé de la connexion Wi-Fi (principal puis secours),
// de la reconnexion automatique en cours de route et de mDNS (linn.local).
class NetworkService {
private:
    static constexpr uint32_t CONNECT_TIMEOUT_MS = 10000;

    ////////////////////////////////////////////////////////////////////////////
    // Tente une connexion Wi-Fi vers targetSsid pendant timeoutMs millisecondes
    // et retourne true si la connexion réussit, false en cas de timeout.
    static bool tryConnect(
        const char* targetSsid,
        const char* targetPassword,
        uint32_t timeoutMs
    ) {
        if (targetSsid == nullptr || targetSsid[0] == '\0') return false;

        WiFi.disconnect(false);
        WiFi.begin(targetSsid, targetPassword);
        Serial.printf("Connecting to Wi-Fi (%s) ", targetSsid);

        uint32_t startMs = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < timeoutMs) {
            Serial.print(".");
            vTaskDelay(pdMS_TO_TICKS(500));
        }

        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf(
                "\nConnected to Wi-Fi: %s (IP: %s)\n",
                targetSsid,
                WiFi.localIP().toString().c_str()
            );
            return true;
        }

        Serial.printf("\nFailed to connect to %s\n", targetSsid);
        return false;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Boucle entre le Wi-Fi principal (ssid, 10 s) et le secours (SecourSsid,
    // 10 s) jusqu'à rétablir une connexion station valide.
    static void connectWithFallback() {
        while (true) {
            if (tryConnect(ssid, password, CONNECT_TIMEOUT_MS)) break;
            if (tryConnect(SecourSsid, SecourPassword, CONNECT_TIMEOUT_MS)) break;
        }
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Connecte l'ESP32 au Wi-Fi principal (ssid) puis bascule sur SecourSsid
    // en cas d'échec, avant de démarrer mDNS (linn.local).
    static void begin() {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(false);
        connectWithFallback();

        MDNS.begin("linn");
        Serial.println("Linn is reachable at http://linn.local");
    }

    ////////////////////////////////////////////////////////////////////////////
    // Vérifie si le Wi-Fi a décroché ; si oui, retente ssid pendant 10 s puis
    // bascule sur SecourSsid, relance mDNS et retourne true.
    static bool reconnectIfNeeded() {
        if (WiFi.status() == WL_CONNECTED) return false;

        Serial.println("[Network] Wi-Fi disconnected, reconnecting...");
        connectWithFallback();

        MDNS.end();
        MDNS.begin("linn");
        Serial.println("Linn is reachable at http://linn.local");
        return true;
    }
};
