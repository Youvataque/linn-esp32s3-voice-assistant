#pragma once

#include "config/Secrets.hpp"
#include "microlink.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>

////////////////////////////////////////////////////////////////////////////////
// Service primitif encapsulant MicroLink (client Tailscale/WireGuard natif)
// pour connecter Linn directement au tailnet sans relais externe.
class TailscaleService {
private:
    microlink_t *_ml = nullptr;
    const char *_prewarmHost = nullptr;

    ////////////////////////////////////////////////////////////////////////////
    // Convertit un état MicroLink en libellé lisible pour les logs série.
    static const char *stateToString(microlink_state_t state) {
        switch (state) {
            case ML_STATE_IDLE:         return "IDLE";
            case ML_STATE_WIFI_WAIT:    return "WIFI_WAIT";
            case ML_STATE_CONNECTING:   return "CONNECTING";
            case ML_STATE_REGISTERING:  return "REGISTERING";
            case ML_STATE_CONNECTED:    return "CONNECTED";
            case ML_STATE_RECONNECTING: return "RECONNECTING";
            case ML_STATE_ERROR:        return "ERROR";
            case ML_STATE_AUTH_FAILED:  return "AUTH_FAILED";
            case ML_STATE_NEEDS_LOGIN:  return "NEEDS_LOGIN";
            default:                    return "UNKNOWN";
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Callback d'état MicroLink affichant les transitions, l'IP 100.x.y.z et
    // préchauffant le tunnel WireGuard vers le pair cible si défini.
    static void onStateChanged(microlink_t *ml, microlink_state_t state, void *userData) {
        auto *self = static_cast<TailscaleService *>(userData);
        Serial.printf("[Tailscale] State -> %s\n", stateToString(state));
        if (state == ML_STATE_CONNECTED) {
            char ipBuf[16] = {};
            microlink_ip_to_str(microlink_get_vpn_ip(ml), ipBuf);
            Serial.printf(
                "[Tailscale] Connected! VPN IP: %s (free SRAM: %u KB)\n",
                ipBuf,
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024)
            );

            if (self != nullptr && self->_prewarmHost != nullptr) {
                uint32_t targetIp = microlink_resolve(ml, self->_prewarmHost);
                if (targetIp != 0) {
                    char targetBuf[16] = {};
                    microlink_ip_to_str(targetIp, targetBuf);
                    Serial.printf("[Tailscale] Pre-warming peer %s (%s)\n", self->_prewarmHost, targetBuf);
                    microlink_request_handshake(ml, targetIp);
                }
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Callback de découverte d'un pair : préchauffe le tunnel dès que l'hôte
    // cible apparaît dans la netmap Tailscale.
    static void onPeerDiscovered(microlink_t *ml, const microlink_peer_info_t *peer, void *userData) {
        auto *self = static_cast<TailscaleService *>(userData);
        if (self == nullptr || self->_prewarmHost == nullptr || peer == nullptr) return;

        uint32_t targetIp = microlink_resolve(ml, self->_prewarmHost);
        if (targetIp != 0 && targetIp == peer->vpn_ip && !microlink_peer_is_up(ml, targetIp)) {
            char targetBuf[16] = {};
            microlink_ip_to_str(targetIp, targetBuf);
            Serial.printf("[Tailscale] Peer found %s (%s), handshake...\n", self->_prewarmHost, targetBuf);
            microlink_request_handshake(ml, targetIp);
        }
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Initialise NVS, crée l'instance MicroLink avec tailnetKey et démarre la
    // connexion asynchrone au tailnet (doit être appelé après le Wi-Fi).
    bool begin(const char *prewarmHost = nullptr) {
        if (_ml != nullptr) return true;

        _prewarmHost = prewarmHost;

        esp_err_t nvsErr = nvs_flash_init();
        if (nvsErr == ESP_ERR_NVS_NO_FREE_PAGES || nvsErr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            nvs_flash_erase();
            nvs_flash_init();
        }

        microlink_config_t cfg{};
        cfg.auth_key = tailnetKey;
        cfg.device_name = "linn";
        cfg.enable_derp = true;
        cfg.enable_stun = true;
        cfg.enable_disco = true;
        cfg.max_peers = 16;

        _ml = microlink_init(&cfg);
        if (_ml == nullptr) {
            Serial.println("[Tailscale] microlink_init failed");
            return false;
        }

        microlink_set_state_callback(_ml, onStateChanged, this);
        microlink_set_peer_callback(_ml, onPeerDiscovered, this);

        esp_err_t err = microlink_start(_ml);
        if (err != ESP_OK) {
            Serial.printf("[Tailscale] microlink_start failed: %s\n", esp_err_to_name(err));
            return false;
        }

        Serial.println("[Tailscale] Connecting to tailnet...");
        return true;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Réattache les sockets MicroLink à la nouvelle interface Wi-Fi sans
    // ré-enregistrer le nœud Tailscale (après un changement/reconnexion Wi-Fi).
    bool rebind() {
        if (_ml == nullptr) return false;

        esp_err_t err = microlink_rebind(_ml);
        if (err != ESP_OK) {
            Serial.printf("[Tailscale] microlink_rebind failed: %s\n", esp_err_to_name(err));
            return false;
        }

        Serial.println("[Tailscale] Rebinding tunnel to new Wi-Fi interface...");
        return true;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Indique si le tunnel Tailscale/WireGuard est actif et prêt.
    bool isConnected() const {
        return _ml != nullptr && microlink_is_connected(_ml);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Retourne l'IP VPN Tailscale (100.x.y.z) de Linn ou une chaîne vide.
    String getVpnIp() const {
        if (_ml == nullptr) return "";
        uint32_t ip = microlink_get_vpn_ip(_ml);
        if (ip == 0) return "";
        char ipBuf[16] = {};
        microlink_ip_to_str(ip, ipBuf);
        return String(ipBuf);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Résout un nom MagicDNS (ex. "mathys-ia.tail19fd2a.ts.net") ou une IP
    // 100.x.y.z en adresse IPv4 Tailscale (chaîne vide si introuvable).
    String resolveHost(const char *hostname) const {
        if (_ml == nullptr || hostname == nullptr) return "";

        uint32_t ip = microlink_parse_ip(hostname);
        if (ip == 0) {
            ip = microlink_resolve(_ml, hostname);
        }
        if (ip == 0) return "";

        char ipBuf[16] = {};
        microlink_ip_to_str(ip, ipBuf);
        return String(ipBuf);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Déclenche le handshake WireGuard vers l'hôte Tailscale cible et attend
    // jusqu'à timeoutMs que le tunnel soit établi (retourne true si prêt).
    bool ensurePeerTunnel(const char *hostname, uint32_t timeoutMs = 5000) {
        if (_ml == nullptr || !isConnected() || hostname == nullptr) return false;

        uint32_t ip = microlink_parse_ip(hostname);
        if (ip == 0) {
            ip = microlink_resolve(_ml, hostname);
        }
        if (ip == 0) return false;

        if (microlink_peer_is_up(_ml, ip)) return true;

        microlink_request_handshake(_ml, ip);
        uint32_t waited = 0;
        while (waited < timeoutMs) {
            vTaskDelay(pdMS_TO_TICKS(100));
            waited += 100;
            if (microlink_peer_is_up(_ml, ip)) return true;
        }

        return microlink_peer_is_up(_ml, ip);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Affiche sur le port série si le pair cible passe en UDP direct (P2P)
    // ou via un relais DERP Tailscale.
    void logPeerPath(const char *hostname) const {
        if (_ml == nullptr || hostname == nullptr) return;

        uint32_t targetIp = microlink_parse_ip(hostname);
        if (targetIp == 0) targetIp = microlink_resolve(_ml, hostname);
        if (targetIp == 0) return;

        int count = microlink_get_peer_count(_ml);
        for (int i = 0; i < count; i++) {
            microlink_peer_info_t info{};
            if (microlink_get_peer_info(_ml, i, &info) == ESP_OK && info.vpn_ip == targetIp) {
                char ipBuf[16] = {};
                microlink_ip_to_str(targetIp, ipBuf);
                Serial.printf(
                    "[Tailscale] Peer %s (%s) path=%s\n",
                    hostname,
                    ipBuf,
                    info.direct_path ? "DIRECT_P2P" : "DERP_RELAY"
                );
                return;
            }
        }
    }
};
