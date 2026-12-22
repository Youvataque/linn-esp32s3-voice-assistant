#pragma once

#include <LovyanGFX.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "assets/Emotion.hpp"
#include "assets/FacePatterns.hpp"
#include "types/FacePose.hpp"

////////////////////////////////////////////////////////////////////////////////
// Moteur de dessin procédural du visage CRT de Linn sur écran SPI 320x170
// couleur (fond noir pur, scanlines et allumage cathodique).
class FaceRenderer {
private:
    ////////////////////////////////////////////////////////////////////////////
    // Interpole linéairement deux couleurs RGB888 selon un facteur alpha [0..1].
    static uint32_t blendRgb888(uint32_t bg, uint32_t fg, float alpha) {
        float a = std::clamp(alpha, 0.0f, 1.0f);
        uint8_t br = (bg >> 16) & 0xFF;
        uint8_t bgC = (bg >> 8) & 0xFF;
        uint8_t bb = bg & 0xFF;
        uint8_t fr = (fg >> 16) & 0xFF;
        uint8_t fgC = (fg >> 8) & 0xFF;
        uint8_t fb = fg & 0xFF;
        uint8_t r = static_cast<uint8_t>(roundf(br + (fr - br) * a));
        uint8_t g = static_cast<uint8_t>(roundf(bgC + (fgC - bgC) * a));
        uint8_t b = static_cast<uint8_t>(roundf(bb + (fb - bb) * a));
        return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Convertit une coordonnée X SVG vers l'écran 320x170 avec échelle CRT.
    static float toX(const FacePose& pose, float svgX) {
        float sx = std::max(0.01f, pose.crtW);
        return FacePatterns::SCREEN_CX
            + (svgX - FacePatterns::SVG_CX) * FacePatterns::SCALE_X * sx;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Convertit une coordonnée Y SVG (avec flottement bobY) vers l'écran CRT.
    static float toY(const FacePose& pose, float svgY) {
        float sy = std::max(0.015f, pose.crtH);
        return FacePatterns::SCREEN_CY
            + (svgY + pose.bobY - FacePatterns::SVG_CY) * FacePatterns::SCALE_Y * sy;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Convertit une coordonnée Y fixe du tube CRT (grille / faisceau / scan).
    static float toGlassY(const FacePose& pose, float screenY) {
        float sy = std::max(0.015f, pose.crtH);
        return FacePatterns::SCREEN_CY + (screenY - FacePatterns::SCREEN_CY) * sy;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Trace une courbe de Bézier quadratique épaisse et lissée (anti-aliasée).
    static void drawThickQuadBezier(
        lgfx::LGFX_Sprite& canvas,
        float x0, float y0,
        float x1, float y1,
        float x2, float y2,
        float radius,
        uint32_t color
    ) {
        constexpr int STEPS = 10;
        float prevX = x0;
        float prevY = y0;

        for (int i = 1; i <= STEPS; i++) {
            float t = static_cast<float>(i) / static_cast<float>(STEPS);
            float u = 1.0f - t;
            float px = u * u * x0 + 2.0f * u * t * x1 + t * t * x2;
            float py = u * u * y0 + 2.0f * u * t * y1 + t * t * y2;
            canvas.drawWideLine(prevX, prevY, px, py, radius, color);
            prevX = px;
            prevY = py;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dessine les lignes de balayage sombres CRT par-dessus tout le visage.
    static void drawCrtScanlines(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        float sy = std::max(0.015f, pose.crtH);
        int32_t thickness = std::max<int32_t>(1, static_cast<int32_t>(roundf(2.0f * sy)));

        for (int32_t y = 3; y < FacePatterns::SCREEN_H; y += 6) {
            int32_t gy = static_cast<int32_t>(roundf(toGlassY(pose, static_cast<float>(y))));
            canvas.fillRect(0, gy, FacePatterns::SCREEN_W, thickness, FacePatterns::COLOR_INK);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dessine le polygone officiel d'un sourcil de Linn (6 sommets, 4 triangles).
    static void drawEyebrow(
        lgfx::LGFX_Sprite& canvas,
        const FacePose& pose,
        float svgCx, float svgCy,
        float angleDeg, float side
    ) {
        float rad = angleDeg * FacePatterns::DEG_TO_RAD_F;
        float ca = cosf(rad);
        float sa = sinf(rad);

        int32_t px[6];
        int32_t py[6];
        for (int i = 0; i < 6; i++) {
            float lx = FacePatterns::BROW_VX[i] * side;
            float ly = FacePatterns::BROW_VY[i];
            float rx = lx * ca - ly * sa;
            float ry = lx * sa + ly * ca;
            px[i] = static_cast<int32_t>(roundf(toX(pose, svgCx + rx)));
            py[i] = static_cast<int32_t>(roundf(toY(pose, svgCy + ry)));
        }

        canvas.fillTriangle(px[0], py[0], px[1], py[1], px[2], py[2], FacePatterns::COLOR_PATTERN);
        canvas.fillTriangle(px[0], py[0], px[2], py[2], px[5], py[5], FacePatterns::COLOR_PATTERN);
        canvas.fillTriangle(px[5], py[5], px[2], py[2], px[3], py[3], FacePatterns::COLOR_PATTERN);
        canvas.fillTriangle(px[5], py[5], px[3], py[3], px[4], py[4], FacePatterns::COLOR_PATTERN);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dessine la bouche ouverte (parole / surprise) par profil parabolique.
    static void drawOpenMouth(
        lgfx::LGFX_Sprite& canvas,
        float cx, float topY,
        float halfW, float topDrop, float bottomY
    ) {
        int32_t xStart = static_cast<int32_t>(roundf(cx - halfW));
        int32_t xEnd = static_cast<int32_t>(roundf(cx + halfW));
        if (xEnd <= xStart) return;

        for (int32_t x = xStart; x <= xEnd; x++) {
            float u = (static_cast<float>(x) - cx) / halfW;
            float arch = 1.0f - u * u;
            if (arch < 0.0f) continue;
            int32_t yTop = static_cast<int32_t>(roundf(topY + topDrop * arch));
            int32_t yBot = static_cast<int32_t>(roundf(topY + (bottomY - topY) * arch));
            if (yBot < yTop) yBot = yTop;
            canvas.drawFastVLine(x, yTop, yBot - yTop + 1, FacePatterns::COLOR_PATTERN);
        }

        canvas.fillSmoothCircle(xStart, static_cast<int32_t>(roundf(topY)), 3, FacePatterns::COLOR_PATTERN);
        canvas.fillSmoothCircle(xEnd, static_cast<int32_t>(roundf(topY)), 3, FacePatterns::COLOR_PATTERN);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Dessine la bouche ondulée utilisée pour les états honteux et confus.
    static void drawWavyMouth(
        lgfx::LGFX_Sprite& canvas,
        const FacePose& pose,
        float svgCx, float svgCy,
        float svgHalfW, float svgAmp
    ) {
        constexpr int STEPS = 16;
        float radius = 4.0f * std::min(1.0f, std::max(0.2f, pose.crtH));
        float prevX = toX(pose, svgCx - svgHalfW);
        float prevY = toY(pose, svgCy);

        for (int i = 1; i <= STEPS; i++) {
            float t = static_cast<float>(i) / static_cast<float>(STEPS);
            float sx = svgCx - svgHalfW + t * (svgHalfW * 2.0f);
            float sy = svgCy + sinf(t * 3.14159265f * 4.0f) * svgAmp;
            float px = toX(pose, sx);
            float py = toY(pose, sy);
            canvas.drawWideLine(prevX, prevY, px, py, radius, FacePatterns::COLOR_PATTERN);
            prevX = px;
            prevY = py;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rendu des yeux de Linn (ovales, chevrons ^ ^, zen U U, sommeil - -).
    static void drawEyes(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        float cross = std::max(0.0f, -pose.mood);
        float sh = pose.shame;
        float baseScale = (1.0f - 0.92f * pose.blink) * (1.0f - 0.22f * cross) * (1.0f - 0.35f * sh);
        float shameLookX = pose.lookX - 12.0f * sh;
        float shameLookY = pose.lookY + 14.0f * sh;
        float strokeScale = std::min(1.0f, std::max(0.2f, pose.crtH));

        if (pose.sleep >= 0.5f) {
            for (int i = 0; i < 2; i++) {
                float ex = FacePatterns::EYE_X[i];
                drawThickQuadBezier(
                    canvas,
                    toX(pose, ex - 22.0f), toY(pose, 274.0f),
                    toX(pose, ex), toY(pose, 286.0f),
                    toX(pose, ex + 22.0f), toY(pose, 274.0f),
                    4.0f * strokeScale,
                    FacePatterns::COLOR_PATTERN
                );
            }
            return;
        }

        if (pose.zen >= 0.5f && pose.happy < 0.5f) {
            for (int i = 0; i < 2; i++) {
                float ex = FacePatterns::EYE_X[i];
                drawThickQuadBezier(
                    canvas,
                    toX(pose, ex - 22.0f), toY(pose, 268.0f),
                    toX(pose, ex), toY(pose, 290.0f),
                    toX(pose, ex + 22.0f), toY(pose, 268.0f),
                    5.0f * strokeScale,
                    FacePatterns::COLOR_PATTERN
                );
            }
            return;
        }

        if (pose.happy >= 0.5f) {
            float r = 6.0f * strokeScale;
            for (int i = 0; i < 2; i++) {
                float ex = FacePatterns::EYE_X[i] + pose.lookX * 0.4f;
                float xL = toX(pose, ex - 22.0f);
                float xM = toX(pose, ex);
                float xR = toX(pose, ex + 22.0f);
                float yBot = toY(pose, 284.0f);
                float yTop = toY(pose, 256.0f);
                canvas.drawWideLine(xL, yBot, xM, yTop, r, FacePatterns::COLOR_PATTERN);
                canvas.drawWideLine(xM, yTop, xR, yBot, r, FacePatterns::COLOR_PATTERN);
            }
            return;
        }

        float scales[2] = {baseScale * pose.eyeScaleL, baseScale * pose.eyeScaleR};
        int32_t rx = std::max<int32_t>(
            1, static_cast<int32_t>(roundf(22.0f * FacePatterns::SCALE_X * std::max(0.01f, pose.crtW)))
        );
        for (int i = 0; i < 2; i++) {
            int32_t ry = std::max<int32_t>(
                1,
                static_cast<int32_t>(roundf(
                    28.0f * FacePatterns::SCALE_Y
                    * std::max(0.015f, pose.crtH)
                    * std::max(0.06f, scales[i])
                ))
            );
            int32_t cx = static_cast<int32_t>(roundf(toX(pose, FacePatterns::EYE_X[i] + shameLookX)));
            int32_t cy = static_cast<int32_t>(roundf(toY(pose, 270.0f + shameLookY)));
            canvas.fillEllipse(cx, cy, rx, ry, FacePatterns::COLOR_PATTERN);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rendu des sourcils de Linn (masqués en mode ravi ^ ^ ou sommeil).
    static void drawEyebrows(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        if (pose.happy >= 0.5f || pose.sleep >= 0.5f) return;

        float happy = std::max(0.0f, pose.mood);
        float cross = std::max(0.0f, -pose.mood);
        float sh = pose.shame;
        float baseY = 226.0f - 9.0f * happy + 8.0f * cross - 7.0f * sh + pose.lookY * 0.6f;

        float offsets[2] = {pose.browOffsetL, pose.browOffsetR};
        float extraAngles[2] = {pose.browAngleL, pose.browAngleR};
        float sides[2] = {-1.0f, 1.0f};

        for (int i = 0; i < 2; i++) {
            float side = sides[i];
            float cx = 300.0f + side * 48.0f + pose.lookX - 8.0f * sh;
            float cy = baseY + offsets[i];
            float angle = side * (18.0f * pose.mood + 22.0f * sh) + extraAngles[i];
            drawEyebrow(canvas, pose, cx, cy, angle, side);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rendu des traits de gêne sur les joues (/// ///) avec fondu d'opacité.
    static void drawShameBlush(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        float alpha = std::clamp((pose.shame - 0.3f) * 2.0f, 0.0f, 1.0f);
        if (alpha <= 0.02f) return;

        uint32_t color = blendRgb888(FacePatterns::COLOR_INK, FacePatterns::COLOR_PATTERN, alpha);
        float r = 2.0f * std::min(1.0f, std::max(0.2f, pose.crtH));

        for (int s = 0; s < 2; s++) {
            for (int i = 0; i < 3; i++) {
                float x0 = FacePatterns::BLUSH_X[s] + i * 12.0f;
                float y0 = 312.0f;
                canvas.drawWideLine(
                    toX(pose, x0), toY(pose, y0),
                    toX(pose, x0 - 6.0f), toY(pose, y0 + 10.0f),
                    r, color
                );
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rendu de la bouche (ouverte, ondulée, sommeil ou sourire/moue courbé).
    static void drawMouth(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        float sh = pose.shame;
        float smile = 326.0f + (pose.mood >= 0.0f ? 10.0f * pose.mood : 22.0f * pose.mood);
        float strokeScale = std::min(1.0f, std::max(0.2f, pose.crtH));

        if (pose.mouth >= 0.05f) {
            float topY = toY(pose, 318.0f);
            float bottomY = toY(pose, 326.0f + 34.0f * pose.mouth);
            float halfW = (28.0f + 2.0f * pose.mouth) * FacePatterns::SCALE_X
                * std::max(0.01f, pose.crtW);
            float topDrop = (4.0f + 4.0f * pose.mouth) * FacePatterns::SCALE_Y
                * std::max(0.015f, pose.crtH);
            drawOpenMouth(
                canvas, toX(pose, 300.0f + pose.lookX * 0.15f), topY, halfW, topDrop, bottomY
            );
            return;
        }

        if (pose.wavyMouth >= 0.5f || sh > 0.5f) {
            float offsetX = -8.0f * sh;
            drawWavyMouth(canvas, pose, 300.0f + offsetX, 324.0f, 18.0f, 5.0f);
            return;
        }

        if (pose.sleep >= 0.5f) {
            drawThickQuadBezier(
                canvas,
                toX(pose, 284.0f), toY(pose, 322.0f),
                toX(pose, 300.0f), toY(pose, 330.0f),
                toX(pose, 316.0f), toY(pose, 322.0f),
                3.5f * strokeScale,
                FacePatterns::COLOR_PATTERN
            );
            return;
        }

        drawThickQuadBezier(
            canvas,
            toX(pose, 276.0f), toY(pose, 318.0f),
            toX(pose, 300.0f), toY(pose, smile - 10.0f * sh),
            toX(pose, 324.0f), toY(pose, 318.0f),
            5.0f * strokeScale,
            FacePatterns::COLOR_PATTERN
        );
    }

    ////////////////////////////////////////////////////////////////////////////
    // Rendu des indicateurs animés sur le côté droit (. . ., ?, z Z).
    static void drawOverlays(
        lgfx::LGFX_Sprite& canvas,
        const FacePose& pose,
        Emotion emotion,
        float time
    ) {
        if (pose.crtH < 0.85f) return;

        if (emotion == Emotion::Thinking) {
            for (int i = 0; i < 3; i++) {
                float wave = sinf(time * 4.5f - i * 0.9f);
                int32_t r = (wave > 0.25f) ? 6 : 4;
                int32_t dy = static_cast<int32_t>(roundf(-wave * 4.0f));
                canvas.fillSmoothCircle(262 + i * 18, 32 + dy, r, FacePatterns::COLOR_PATTERN);
            }
        } else if (emotion == Emotion::Confused) {
            float dy = sinf(time * 4.0f) * 4.0f;
            float cx = 282.0f;
            float cy = 34.0f + dy;
            drawThickQuadBezier(
                canvas,
                cx - 10.0f, cy - 8.0f,
                cx, cy - 22.0f,
                cx + 10.0f, cy - 8.0f,
                3.0f, FacePatterns::COLOR_PATTERN
            );
            canvas.drawWideLine(cx + 10.0f, cy - 8.0f, cx, cy + 4.0f, 3.0f, FacePatterns::COLOR_PATTERN);
            canvas.drawWideLine(cx, cy + 4.0f, cx, cy + 10.0f, 3.0f, FacePatterns::COLOR_PATTERN);
            canvas.fillSmoothCircle(
                static_cast<int32_t>(roundf(cx)),
                static_cast<int32_t>(roundf(cy + 20.0f)),
                3, FacePatterns::COLOR_PATTERN
            );
        } else if (emotion == Emotion::Sleeping) {
            for (int i = 0; i < 2; i++) {
                float phase = fmodf(time * 0.42f + i * 0.5f, 1.0f);
                float alpha = sinf(phase * 3.14159265f);
                uint32_t color = blendRgb888(FacePatterns::COLOR_INK, FacePatterns::COLOR_PATTERN, alpha);
                float zx = 264.0f + phase * 26.0f;
                float zy = 58.0f - phase * 40.0f;
                float s = 9.0f + phase * 8.0f;
                float r = 1.8f + phase * 0.8f;
                canvas.drawWideLine(zx, zy, zx + s, zy, r, color);
                canvas.drawWideLine(zx + s, zy, zx, zy + s, r, color);
                canvas.drawWideLine(zx, zy + s, zx + s, zy + s, r, color);
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Applique le voile lumineux d'allumage CRT et le flash blanc horizontal.
    static void drawCrtPowerEffects(lgfx::LGFX_Sprite& canvas, const FacePose& pose) {
        if (pose.glow > 0.01f) {
            uint8_t alpha = static_cast<uint8_t>(
                roundf(std::clamp(pose.glow * 0.55f, 0.0f, 1.0f) * 255.0f)
            );
            if (alpha > 0) {
                canvas.fillRectAlpha(
                    0, 0, FacePatterns::SCREEN_W, FacePatterns::SCREEN_H,
                    alpha, FacePatterns::COLOR_PATTERN
                );
            }
        }

        if (pose.crtH < 0.25f && pose.crtW > 0.0f) {
            float sx = std::max(0.01f, pose.crtW);
            float opacity = std::clamp(1.0f - pose.crtH * 4.0f, 0.0f, 1.0f);
            uint8_t alpha = static_cast<uint8_t>(roundf(opacity * 255.0f));
            int32_t w = std::max<int32_t>(4, static_cast<int32_t>(roundf(FacePatterns::SCREEN_W * sx)));
            int32_t x = (FacePatterns::SCREEN_W - w) / 2;
            int32_t y = static_cast<int32_t>(FacePatterns::SCREEN_CY) - 2;
            if (alpha >= 250) {
                canvas.fillRoundRect(x, y, w, 5, 2, FacePatterns::COLOR_WHITE);
            } else if (alpha > 0) {
                canvas.fillRectAlpha(x, y, w, 5, alpha, FacePatterns::COLOR_WHITE);
            }
        }
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Dessine une frame complète du visage CRT de Linn dans le sprite 320x170.
    static void draw(
        lgfx::LGFX_Sprite& canvas,
        const FacePose& pose,
        Emotion emotion,
        float time
    ) {
        canvas.fillScreen(FacePatterns::COLOR_INK);

        if (pose.crtH >= 0.015f) {
            float sx = std::max(0.01f, pose.crtW);
            float sy = std::max(0.015f, pose.crtH);
            int32_t clipW = std::min<int32_t>(
                FacePatterns::SCREEN_W,
                std::max<int32_t>(1, static_cast<int32_t>(roundf(FacePatterns::SCREEN_W * sx)))
            );
            int32_t clipH = std::min<int32_t>(
                FacePatterns::SCREEN_H,
                std::max<int32_t>(1, static_cast<int32_t>(roundf(FacePatterns::SCREEN_H * sy)))
            );
            int32_t clipX = (FacePatterns::SCREEN_W - clipW) / 2;
            int32_t clipY = (FacePatterns::SCREEN_H - clipH) / 2;

            canvas.setClipRect(clipX, clipY, clipW, clipH);
            drawEyes(canvas, pose);
            drawEyebrows(canvas, pose);
            drawShameBlush(canvas, pose);
            drawMouth(canvas, pose);
            drawOverlays(canvas, pose, emotion, time);
            drawCrtScanlines(canvas, pose);
            canvas.clearClipRect();
        }

        drawCrtPowerEffects(canvas, pose);
    }
};
