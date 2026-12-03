//
//  OpenDolbyDSP.hpp
//  OpenDolby (v5 Pro Engine — Dolby DAX3 + Boom 3D Architecture Synthesis)
//
//  6-stage real-time psychoacoustic DSP engine (100% inline SSE2, zero libm, zero heap):
//    Stage 1: Speaker Protection HPF + Silence-Aware Idle Bypass
//    Stage 2: Dynamic Loudness-Aware Harmonic Virtual Bass (Woofer Excitation)
//    Stage 3: 10-Band Hybrid Shelf/Peaking EQ (Low-Shelf @ 62 Hz + 8 Peaking + High-Shelf @ 12 kHz)
//             + Dialogue Presence Bell + High-Frequency Tweeter Fidelity Exciter
//    Stage 4: Dual-Branch Spatial Virtualizer (Bass-Mono <250 Hz; Mid/High Direct L/R +
//             Dedicated Surround-Side Branch with All-Pass Decorrelator, Independent Side DRC,
//             and 2-Tap Anti-Phase Micro-Ambience Diffuser)
//    Stage 5: 3-Band Linkwitz-Riley 4th-Order (LR4) Multiband DRC
//             (Independent Bass MBDRC / Mid Vocal Regulator / High Sibilance Suppressor)
//    Stage 6: 2 ms Lookahead True-Peak Limiter + Per-Channel Safety Limiter + C1 Soft Ceiling
//    + Click-Free 15 ms Crossfade on Preset / Parameter Hot-Swap
//

#ifndef OPENDOLBY_DSP_HPP
#define OPENDOLBY_DSP_HPP

#include "OpenDolbyShared.hpp"
#include "OpenDolbyMath.hpp"

namespace OpenDolby {

static constexpr uint32_t kMaxLookaheadFrames = 384;  // 2 ms @ 192 kHz (96 frames @ 48 kHz)
static constexpr uint32_t kMaxAmbienceFrames  = 4096; // power-of-2 ring for 3D early-reflection diffuser (~42 ms @ 96k)
static constexpr uint32_t kMaxXtcFrames       = 64;   // power-of-2 ring for 0.21 ms acoustic crosstalk cancellation

struct BiquadCoeffs {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    bool  active = false;
};

struct BiquadState {
    float z1 = 0.0f, z2 = 0.0f;
    void reset() { z1 = 0.0f; z2 = 0.0f; }
    inline float process(float x, const BiquadCoeffs &c) {
        if (!c.active) return x;
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

// Linkwitz-Riley 4th-order = two cascaded 2nd-order Butterworth biquads (sums flat!)
struct LR4FilterState {
    BiquadState s1{};
    BiquadState s2{};
    void reset() { s1.reset(); s2.reset(); }
    inline float process(float x, const BiquadCoeffs &c) {
        return s2.process(s1.process(x, c), c);
    }
};

struct AllPass1State {
    float x1 = 0.0f;
    float y1 = 0.0f;
    void reset() { x1 = 0.0f; y1 = 0.0f; }
    inline float process(float x, float a) {
        const float y = -a * x + x1 + a * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

struct BandDrcState {
    float rmsEnv = 0.01f;
    float gain   = 1.0f;
    void reset() { rmsEnv = 0.01f; gain = 1.0f; }
};

struct CompiledEndpointBank {
    uint32_t     generation      = 0;
    bool         enabled         = false;
    uint32_t     sampleRate      = 48000;
    uint32_t     lookaheadFrames = 96;
    uint32_t     xfadeFrames     = 720; // 15 ms click-free crossfade @ 48 kHz
    uint32_t     xtcDelayFrames  = 10;  // ~0.21 ms ITD for laptop speaker crosstalk cancellation
    uint32_t     ambTapL1        = 528; // ~11.0 ms
    uint32_t     ambTapR1        = 720; // ~15.0 ms
    uint32_t     ambTapL2        = 1104;// ~23.0 ms
    uint32_t     ambTapR2        = 1488;// ~31.0 ms

    BiquadCoeffs hpf{};
    BiquadCoeffs bassExtract{};
    BiquadCoeffs bassBandPass{};
    BiquadCoeffs eq[kOpenDolbyEqBands]{};
    BiquadCoeffs dialogue{};
    BiquadCoeffs sheenHp{};

    // 3-band LR4 crossover (250 Hz & 3500 Hz)
    BiquadCoeffs xoverLowLp{};
    BiquadCoeffs xoverLowHp{};
    BiquadCoeffs xoverHighLp{};
    BiquadCoeffs xoverHighHp{};

    float        preampGain      = 1.0f;
    float        bassMix         = 0.0f;
    float        sheenMix        = 0.0f;
    float        sideGain        = 1.0f;
    float        xtcAmount       = 0.0f; // 0..0.42 acoustic crosstalk cancellation depth
    float        allPassCoef1    = 0.45f;
    float        allPassCoef2    = 0.32f;
    float        ambienceMix     = 0.0f; // 0..0.24 3D room surround diffuser mix
    float        levelerAmount   = 0.0f;

    // Envelope & limiter time constants
    float        lowAtk = 0.002f,  lowRel = 0.00015f;
    float        midAtk = 0.001f,  midRel = 0.00008f;
    float        hiAtk  = 0.004f,  hiRel  = 0.00025f;
    float        drcSlew    = 0.0004f;
    float        limAttack  = 0.08f;
    float        limRelease = 0.00025f;
};

struct EndpointRuntimeState {
    BiquadState    hpf[2]{};
    BiquadState    bassLp{};
    BiquadState    bassBp{};
    BiquadState    eq[kOpenDolbyEqBands][2]{};
    BiquadState    dialogue[2]{};
    BiquadState    sheenHp[2]{};

    LR4FilterState xLowLp[2]{};
    LR4FilterState xLowHp[2]{};
    LR4FilterState xHighLp[2]{};
    LR4FilterState xHighHp[2]{};

    AllPass1State  sideAllPass1{};
    AllPass1State  sideAllPass2{};
    BandDrcState   drcLow{};
    BandDrcState   drcMid{};
    BandDrcState   drcHigh{};
    BandDrcState   drcSide{};       // Independent surround-side DRC (Boom 3D LRSDRC style)

    float          wideRmsEnv   = 0.02f;
    float          peakGain     = 1.0f;
    float          chLimGain[2] = { 1.0f, 1.0f }; // Per-channel safety limiter
    uint32_t       compiledSr   = 0;
    uint32_t       lastGen      = 0;
    uint32_t       xfadeRem     = 0;
    uint32_t       xfadeTotal   = 1;
    uint32_t       silentBlocks = 0;

    // Smoothed live parameters (zero zipper noise while dragging App sliders)
    float          curPreamp    = 1.0f;
    float          curBassMix   = 0.0f;
    float          curSideGain  = 1.0f;
    float          curXtcAmt    = 0.0f;
    float          curAmbMix    = 0.0f;
    float          curLeveler   = 0.0f;

    float          laBufL[kMaxLookaheadFrames]{};
    float          laBufR[kMaxLookaheadFrames]{};
    uint32_t       laWriteIdx = 0;

    float          xtcBufL[kMaxXtcFrames]{};
    float          xtcBufR[kMaxXtcFrames]{};
    uint32_t       xtcWriteIdx = 0;

    float          ambBufL[kMaxAmbienceFrames]{};
    float          ambBufR[kMaxAmbienceFrames]{};
    float          ambDampL = 0.0f;
    float          ambDampR = 0.0f;
    uint32_t       ambWriteIdx = 0;

    void reset();
};

class DspProcessor {
public:
    DspProcessor();

    static void fillPresetEndpoint(OpenDolbyEndpointConfig &ep, OpenDolbyPresetId preset, bool isHeadphone);
    static void fillDefaultConfig(OpenDolbyConfig &cfg, OpenDolbyPresetId spkPreset = kOpenDolbyPresetDynamic);
    static bool validateConfig(const OpenDolbyConfig &cfg);

    void setConfig(const OpenDolbyConfig &cfg);
    void getConfig(OpenDolbyConfig &outCfg) const;
    void applyPreset(bool isHeadphone, OpenDolbyPresetId preset);

    void resetEndpoint(bool isExternal, uint32_t sampleRate);
    void processOutput(bool isExternal,
                       float *interleavedSamples,
                       uint32_t numFrames,
                       uint32_t numChannels,
                       uint32_t sampleRate);

    uint64_t speakerFrames() const   { return __atomic_load_n(&mSpeakerFrames, __ATOMIC_RELAXED); }
    uint64_t headphoneFrames() const { return __atomic_load_n(&mHeadphoneFrames, __ATOMIC_RELAXED); }
    uint32_t lastSampleRate() const  { return __atomic_load_n(&mLastSampleRate, __ATOMIC_RELAXED); }

private:
    static void compileEndpoint(const OpenDolbyEndpointConfig &cfg, uint32_t sr, uint32_t gen, CompiledEndpointBank &out);
    static BiquadCoeffs makeHighPass(float fc, float q, float sr);
    static BiquadCoeffs makeLowPass(float fc, float q, float sr);
    static BiquadCoeffs makeBandPass(float fc, float q, float sr);
    static BiquadCoeffs makeLowShelf(float fc, float slope, float gainDb, float sr);
    static BiquadCoeffs makeHighShelf(float fc, float slope, float gainDb, float sr);
    static BiquadCoeffs makePeakingEq(float fc, float q, float gainDb, float sr);

    void recompileLocked(uint32_t spkSr, uint32_t hpSr);

    OpenDolbyConfig      mConfig{};
    CompiledEndpointBank mSpkBanks[2]{};
    CompiledEndpointBank mHpBanks[2]{};
    volatile uint32_t    mSpkActive = 0;
    volatile uint32_t    mHpActive  = 0;
    uint32_t             mGenSeq    = 1;

    EndpointRuntimeState mSpkState{};
    EndpointRuntimeState mHpState{};

    volatile uint64_t    mSpeakerFrames   = 0;
    volatile uint64_t    mHeadphoneFrames = 0;
    volatile uint32_t    mLastSampleRate  = 48000;
};

} // namespace OpenDolby

#endif // OPENDOLBY_DSP_HPP
