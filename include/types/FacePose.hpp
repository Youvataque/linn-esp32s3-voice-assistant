#pragma once

////////////////////////////////////////////////////////////////////////////////
// Paramètres continus d'une pose faciale de Linn, interpolés par ressorts
// amortis (repris du modèle TypeScript de linn_drawing.tsx / useLinnPose.ts).
struct FacePose {
    float mood = 0.3f;
    float shame = 0.0f;
    float happy = 0.0f;
    float zen = 0.0f;
    float sleep = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    float mouth = 0.0f;
    float blink = 0.0f;
    float eyeScaleL = 1.0f;
    float eyeScaleR = 1.0f;
    float browOffsetL = 0.0f;
    float browOffsetR = 0.0f;
    float browAngleL = 0.0f;
    float browAngleR = 0.0f;
    float wavyMouth = 0.0f;
    float bobY = 0.0f;
    float crtW = 0.0f;
    float crtH = 0.0f;
    float glow = 0.0f;
};
