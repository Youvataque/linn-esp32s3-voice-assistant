#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

////////////////////////////////////////////////////////////////////////////////
// Codec IMA ADPCM 4-bit autonome par trame (header 4 octets : predictor LE,
// step_index, flags) divisant par 4 le débit audio WebSocket (256 -> 64 kbps).
class AdpcmService {
public:
    static constexpr size_t HEADER_SIZE = 4;

private:
    static constexpr int8_t INDEX_TABLE[16] = {
        -1, -1, -1, -1, 2, 4, 6, 8,
        -1, -1, -1, -1, 2, 4, 6, 8
    };

    static constexpr int16_t STEP_TABLE[89] = {
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
        19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
        50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
        130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
        337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
        2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
        5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
        15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
    };

    ////////////////////////////////////////////////////////////////////////////
    // Encode un échantillon PCM 16-bit en nibble IMA 4-bit et met à jour l'état.
    static uint8_t encodeNibble(int16_t sample, int32_t& predictor, int32_t& index) {
        int32_t step = STEP_TABLE[index];
        int32_t diff = static_cast<int32_t>(sample) - predictor;
        uint8_t nibble = 0;

        if (diff < 0) {
            nibble = 8;
            diff = -diff;
        }

        int32_t vpdiff = step >> 3;
        if (diff >= step) {
            nibble |= 4;
            diff -= step;
            vpdiff += step;
        }
        step >>= 1;
        if (diff >= step) {
            nibble |= 2;
            diff -= step;
            vpdiff += step;
        }
        step >>= 1;
        if (diff >= step) {
            nibble |= 1;
            vpdiff += step;
        }

        predictor += (nibble & 8) ? -vpdiff : vpdiff;
        predictor = std::clamp<int32_t>(predictor, -32768, 32767);
        index = std::clamp<int32_t>(index + INDEX_TABLE[nibble], 0, 88);
        return nibble;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Décode un nibble IMA 4-bit en échantillon PCM 16-bit et met à jour l'état.
    static int16_t decodeNibble(uint8_t nibble, int32_t& predictor, int32_t& index) {
        int32_t step = STEP_TABLE[index];
        int32_t vpdiff = step >> 3;
        if (nibble & 4) vpdiff += step;
        if (nibble & 2) vpdiff += step >> 1;
        if (nibble & 1) vpdiff += step >> 2;

        predictor += (nibble & 8) ? -vpdiff : vpdiff;
        predictor = std::clamp<int32_t>(predictor, -32768, 32767);
        index = std::clamp<int32_t>(index + INDEX_TABLE[nibble], 0, 88);
        return static_cast<int16_t>(predictor);
    }

public:
    ////////////////////////////////////////////////////////////////////////////
    // Calcule la taille exacte en octets d'une trame ADPCM pour sampleCount
    // échantillons PCM (4 octets d'en-tête + ceil((sampleCount - 1) / 2)).
    static constexpr size_t encodedSize(size_t sampleCount) {
        return sampleCount == 0 ? 0 : HEADER_SIZE + (sampleCount / 2);
    }

    ////////////////////////////////////////////////////////////////////////////
    // Encode un bloc PCM 16-bit en trame IMA ADPCM autonome dans outBuf et
    // retourne le nombre d'octets écrits (stepIndex est conservé inter-trames).
    static size_t encode(
        const int16_t *pcm,
        size_t sampleCount,
        uint8_t *outBuf,
        size_t outCapacity,
        int32_t& stepIndex
    ) {
        if (pcm == nullptr || outBuf == nullptr || sampleCount == 0) return 0;

        size_t needed = encodedSize(sampleCount);
        if (outCapacity < needed) return 0;

        int32_t predictor = pcm[0];
        int32_t index = std::clamp<int32_t>(stepIndex, 0, 88);
        bool hasPadding = ((sampleCount - 1) & 1U) != 0;

        outBuf[0] = static_cast<uint8_t>(predictor & 0xFF);
        outBuf[1] = static_cast<uint8_t>((predictor >> 8) & 0xFF);
        outBuf[2] = static_cast<uint8_t>(index);
        outBuf[3] = hasPadding ? 1U : 0U;

        size_t outPos = HEADER_SIZE;
        for (size_t i = 1; i < sampleCount; i += 2) {
            uint8_t low = encodeNibble(pcm[i], predictor, index);
            uint8_t high = (i + 1 < sampleCount)
                ? encodeNibble(pcm[i + 1], predictor, index)
                : 0U;
            outBuf[outPos++] = static_cast<uint8_t>(low | (high << 4));
        }

        stepIndex = index;
        return outPos;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Décode une trame IMA ADPCM en flux par lots de 512 échantillons et passe
    // chaque lot PCM 16-bit au callback consumer(const int16_t*, size_t).
    template <typename Consumer>
    static void decodeStream(const uint8_t *data, size_t size, Consumer&& consumer) {
        if (data == nullptr || size < HEADER_SIZE) return;

        int32_t predictor = static_cast<int16_t>(
            static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8)
        );
        int32_t index = std::clamp<int32_t>(data[2], 0, 88);
        bool hasPadding = (data[3] & 1U) != 0;

        size_t dataBytes = size - HEADER_SIZE;
        size_t nibbleCount = dataBytes * 2;
        if (hasPadding && nibbleCount > 0) nibbleCount--;

        constexpr size_t BATCH_SIZE = 512;
        int16_t pcmBuf[BATCH_SIZE];
        size_t count = 0;

        pcmBuf[count++] = static_cast<int16_t>(predictor);

        for (size_t n = 0; n < nibbleCount; n++) {
            uint8_t packed = data[HEADER_SIZE + (n >> 1)];
            uint8_t nibble = (n & 1U) ? ((packed >> 4) & 0x0F) : (packed & 0x0F);
            pcmBuf[count++] = decodeNibble(nibble, predictor, index);

            if (count == BATCH_SIZE) {
                consumer(pcmBuf, count);
                count = 0;
            }
        }

        if (count > 0) {
            consumer(pcmBuf, count);
        }
    }
};
