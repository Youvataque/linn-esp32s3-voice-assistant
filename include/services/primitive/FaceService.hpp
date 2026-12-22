#pragma once

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include "assets/Emotion.hpp"
#include "assets/FacePatterns.hpp"
#include "assets/FaceRenderer.hpp"
#include "config/ScreenConfig.hpp"
#include "types/FacePose.hpp"

////////////////////////////////////////////////////////////////////////////////
// Service primitif pilotant l'état facial de Linn : init SPI ST7789 + sprite
// PSRAM, retour automatique vers l'émotion par défaut et ressorts d'animation.
class FaceService {
public:
    static constexpr uint32_t DEFAULT_REVERT_DELAY_MS = 6000;
    static constexpr uint32_t SCREEN_OFF_DELAY_MS = 10UL * 60UL * 1000UL;

private:
    static constexpr float FACE_SPEED = 9.0f;
    static constexpr float MOUTH_SPEED = 16.0f;
    static constexpr uint8_t LANDSCAPE_ROTATION = 1;
    static constexpr uint8_t DEFAULT_BRIGHTNESS = 160;

    LinnDisplay& _display;
    lgfx::LGFX_Sprite _canvas;
    std::atomic<Emotion> _targetEmotion{Emotion::Sleeping};
    std::atomic<Emotion> _defaultEmotion{Emotion::Sleeping};
    std::atomic<uint32_t> _revertDelayMs{DEFAULT_REVERT_DELAY_MS};
    std::atomic<uint32_t> _lastEmotionChangeMs{0};
    std::atomic<bool> _idleTimerActive{true};
    std::atomic<uint32_t> _idleSinceMs{0};
    FacePose _pose{};
    float _time = 0.0f;
    float _powerOnTime = 0.0f;
    float _nextBlink = 2.4f;
    float _nextGaze = 1.8f;
    float _idleLookX = 0.0f;
    float _idleLookY = 0.0f;
    uint32_t _lastFrameMs = 0;
    bool _screenOff = false;
    bool _initialized = false;

    ////////////////////////////////////////////////////////////////////////////
    // Interpole exponentiellement une valeur vers sa cible (ressort amorti).
    static float approach(float from, float to, float speed, float dt) {
        return from + (to - from) * (1.0f - expf(-speed * dt));
    }

    ////////////////////////////////////////////////////////////////////////////
    // Met à jour la cible de regard aléatoire discrète utilisée au repos.
    void updateIdleGaze() {
        if (_time < _nextGaze) return;

        _nextGaze = _time + 2.2f + (esp_random() % 2800) / 1000.0f;
        if ((esp_random() % 10) < 5) {
            _idleLookX = 0.0f;
            _idleLookY = 0.0f;
        } else {
            _idleLookX = (static_cast<int32_t>(esp_random() % 33) - 16) * 1.0f;
            _idleLookY = (static_cast<int32_t>(esp_random() % 17) - 8) * 1.0f;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Revient à l'émotion par défaut si le délai de retour automatique expire.
    void checkAutoRevert(uint32_t now) {
        uint32_t delayMs = _revertDelayMs.load();
        if (delayMs == 0) return;

        Emotion defaultEmo = _defaultEmotion.load();
        if (_targetEmotion.load() == defaultEmo) return;

        uint32_t lastChange = _lastEmotionChangeMs.load();
        if (static_cast<int32_t>(now - lastChange) >= static_cast<int32_t>(delayMs)) {
            _targetEmotion.store(defaultEmo);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Avance l'allumage CRT, les ressorts de pose et le clignement des yeux.
    void updatePose(Emotion emotion, float dt) {
        _time += dt;
        updateIdleGaze();

        // Allumage cathodique repris de useLinnPose.ts (ligne, ouverture, voile).
        float crtT = _time - _powerOnTime;
        _pose.crtW = std::min(1.0f, crtT / 0.25f);
        if (crtT < 0.25f) {
            _pose.crtH = 0.0f;
            _pose.glow = 0.0f;
        } else {
            float open = std::min(1.0f, (crtT - 0.25f) / 0.30f);
            _pose.crtH = open * (crtT < 0.55f ? 1.06f : 1.0f);
            _pose.glow = std::max(0.0f, 1.0f - (crtT - 0.25f) / 0.75f);
        }

        FacePose target = FacePatterns::computePose(emotion, _time, _idleLookX, _idleLookY);

        _pose.mood = approach(_pose.mood, target.mood, FACE_SPEED, dt);
        _pose.shame = approach(_pose.shame, target.shame, FACE_SPEED, dt);
        _pose.happy = approach(_pose.happy, target.happy, FACE_SPEED, dt);
        _pose.zen = approach(_pose.zen, target.zen, FACE_SPEED, dt);
        _pose.sleep = approach(_pose.sleep, target.sleep, FACE_SPEED, dt);
        _pose.lookX = approach(_pose.lookX, target.lookX, FACE_SPEED, dt);
        _pose.lookY = approach(_pose.lookY, target.lookY, FACE_SPEED, dt);
        _pose.mouth = approach(_pose.mouth, target.mouth, MOUTH_SPEED, dt);
        _pose.eyeScaleL = approach(_pose.eyeScaleL, target.eyeScaleL, FACE_SPEED, dt);
        _pose.eyeScaleR = approach(_pose.eyeScaleR, target.eyeScaleR, FACE_SPEED, dt);
        _pose.browOffsetL = approach(_pose.browOffsetL, target.browOffsetL, FACE_SPEED, dt);
        _pose.browOffsetR = approach(_pose.browOffsetR, target.browOffsetR, FACE_SPEED, dt);
        _pose.browAngleL = approach(_pose.browAngleL, target.browAngleL, FACE_SPEED, dt);
        _pose.browAngleR = approach(_pose.browAngleR, target.browAngleR, FACE_SPEED, dt);
        _pose.wavyMouth = approach(_pose.wavyMouth, target.wavyMouth, FACE_SPEED, dt);
        _pose.bobY = approach(_pose.bobY, target.bobY, FACE_SPEED, dt);

        if (_time > _nextBlink + 0.2f) {
            _nextBlink = _time + 2.5f + (esp_random() % 3000) / 1000.0f;
        }
        bool disableBlink = (_pose.happy >= 0.5f || _pose.zen >= 0.5f || _pose.sleep >= 0.5f);
        _pose.blink = disableBlink ? 0.0f : std::max(0.0f, 1.0f - fabsf(_time - _nextBlink) / 0.1f);
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Initialise FaceService avec une référence vers l'écran SPI LinnDisplay.
    FaceService(LinnDisplay& display): _display(display), _canvas(&display) {}

    ////////////////////////////////////////////////////////////////////////////
    // Initialise l'écran ST7789 en paysage 320x170 et alloue le sprite PSRAM.
    void begin() {
        _display.init();
        _display.setRotation(LANDSCAPE_ROTATION);
        _display.setBrightness(DEFAULT_BRIGHTNESS);
        _display.fillScreen(FacePatterns::COLOR_INK);

        _canvas.setPsram(true);
        _canvas.setColorDepth(16);
        if (!_canvas.createSprite(FacePatterns::SCREEN_W, FacePatterns::SCREEN_H)) {
            Serial.println("[FaceService] Failed to allocate 320x170 sprite");
            return;
        }

        _lastFrameMs = millis();
        _lastEmotionChangeMs.store(_lastFrameMs);
        _idleSinceMs.store(_lastFrameMs);
        _initialized = true;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rallume l'écran (thread-safe) et suspend l'extinction si keepAwake=true.
    void wakeUp(bool keepAwake = false) {
        _idleSinceMs.store(millis());
        _idleTimerActive.store(!keepAwake);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Démarre le compte à rebours d'extinction écran (10 min sans connexion).
    void startIdlePowerOff() {
        _idleSinceMs.store(millis());
        _idleTimerActive.store(true);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Définit l'émotion par défaut et le délai de retour automatique (0 = off).
    void setDefaultEmotion(Emotion emotion, uint32_t revertDelayMs = 0) {
        _defaultEmotion.store(emotion);
        _revertDelayMs.store(revertDelayMs);
        _lastEmotionChangeMs.store(millis());
        _targetEmotion.store(emotion);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Met à jour l'émotion cible (thread-safe, sans accès direct au bus SPI).
    void setEmotion(Emotion emotion) {
        _lastEmotionChangeMs.store(millis());
        _targetEmotion.store(emotion);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Recherche et applique une émotion par son nom (insensible à la casse).
    // Retourne true si trouvée, false si le nom ne correspond à aucune entrée.
    bool setEmotion(const String& name) {
        for (const auto& item : EMOTIONS) {
            if (name.equalsIgnoreCase(item.name)) {
                _lastEmotionChangeMs.store(millis());
                _targetEmotion.store(item.value);
                return true;
            }
        }
        return false;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Retourne l'émotion actuellement demandée pour le visage de Linn.
    Emotion getEmotion() const {
        return _targetEmotion.load();
    }

    ////////////////////////////////////////////////////////////////////////////
    // Gère la veille matérielle (10 min), met à jour l'animation et pousse DMA.
    void update() {
        if (!_initialized) return;

        uint32_t now = millis();
        float dt = std::clamp(static_cast<float>(now - _lastFrameMs) / 1000.0f, 0.001f, 0.25f);
        _lastFrameMs = now;

        bool shouldSleep = _idleTimerActive.load()
            && (now - _idleSinceMs.load() >= SCREEN_OFF_DELAY_MS);
        if (shouldSleep) {
            if (!_screenOff) {
                _display.fillScreen(FacePatterns::COLOR_INK);
                _display.sleep();
                _screenOff = true;
            }
            return;
        }

        if (_screenOff) {
            _display.wakeup();
            _display.setBrightness(DEFAULT_BRIGHTNESS);
            _screenOff = false;
            _powerOnTime = _time;
            _pose.crtW = 0.0f;
            _pose.crtH = 0.0f;
            _pose.glow = 0.0f;
        }

        checkAutoRevert(now);
        Emotion emotion = _targetEmotion.load();
        updatePose(emotion, dt);

        FaceRenderer::draw(_canvas, _pose, emotion, _time);
        _canvas.pushSprite(0, 0);
    }
};
