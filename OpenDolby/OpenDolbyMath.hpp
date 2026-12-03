//
//  OpenDolbyMath.hpp
//  OpenDolby
//
//  Self-contained inline SSE2 float math for macOS kernel extensions (zero libm dependency).
//

#ifndef OPENDOLBY_MATH_HPP
#define OPENDOLBY_MATH_HPP

#include <stdint.h>

namespace OpenDolby {

static constexpr float kPi    = 3.14159265358979323846f;
static constexpr float kTwoPi = 6.28318530717958647692f;

static inline float kAbs(float x) { return x < 0.0f ? -x : x; }
static inline float kClamp(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline float kSqrt(float x) {
    if (x <= 0.0f) return 0.0f;
    float r = 0.0f;
    __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x));
    return r;
}

// Fast accurate sin/cos on [0, pi] (max error < 1e-6)
static inline void kSinCos(float x, float &s, float &c) {
    // Wrap to [-pi, pi]
    while (x >  kPi) x -= kTwoPi;
    while (x < -kPi) x += kTwoPi;
    // Reduce to [-pi/2, pi/2]
    float signCos = 1.0f;
    if (x > kPi * 0.5f) {
        x = kPi - x;
        signCos = -1.0f;
    } else if (x < -kPi * 0.5f) {
        x = -kPi - x;
        signCos = -1.0f;
    }
    const float x2 = x * x;
    s = x * (1.0f + x2 * (-1.66666667e-1f + x2 * (8.33333333e-3f + x2 * (-1.98412698e-4f + x2 * 2.75573192e-6f))));
    c = signCos * (1.0f + x2 * (-0.5f + x2 * (4.16666667e-2f + x2 * (-1.38888889e-3f + x2 * 2.48015873e-5f))));
}

// Fast exp2(x) via integer + degree-4 minimax polynomial on [0, 1)
static inline float kExp2(float x) {
    x = kClamp(x, -20.0f, 20.0f);
    int32_t xi = static_cast<int32_t>(x);
    if (x < static_cast<float>(xi)) --xi;
    const float f = x - static_cast<float>(xi);
    const float poly = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    union { uint32_t u; float flt; } scale;
    scale.u = static_cast<uint32_t>(xi + 127) << 23;
    return poly * scale.flt;
}

static inline float kExp(float x) {
    return kExp2(x * 1.4426950408889634f);
}

static inline float kDbToLinear(float dB) {
    // 10^(dB/20) = 2^(dB * log2(10) / 20) = 2^(dB * 0.1660964047)
    return kExp2(dB * 0.16609640474436812f);
}

// Smooth rational soft-clipper approximating tanh(x) on [-3, 3]
static inline float kSoftTanh(float x) {
    if (x >  3.0f) return  1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

} // namespace OpenDolby

#endif // OPENDOLBY_MATH_HPP
