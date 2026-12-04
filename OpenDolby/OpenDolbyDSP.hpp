//
//  OpenDolbyDSP.hpp
//  OpenDolby (v12 — DAX3 + Boom3D + DTS/SRS + SBX + Waves + ViPER + BBE + Audyssey + Hadamard FDN + BS.1770 + Apple Sliding-HPF & Thermal)
//

#ifndef OPENDOLBY_DSP_HPP
#define OPENDOLBY_DSP_HPP

#include "OpenDolbyShared.hpp"
#include "OpenDolbyMath.hpp"

namespace OpenDolby {

static constexpr uint32_t kMaxLookaheadFrames = 384;
static constexpr uint32_t kMaxFdnFrames       = 4096; // max prime delay line for 4x4 Hadamard FDN
static constexpr uint32_t kMaxXtcFrames       = 64;
static constexpr uint32_t kMaxBbeFrames       = 256; // up to ~2.5 ms phase-alignment delay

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

struct TptSvfState {
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;
    void reset() { ic1eq = 0.0f; ic2eq = 0.0f; }
    inline float processHp(float v0, float g, float k) {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = v0 - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;
        return v0 - k * v1 - v2;
    }
};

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
    bool         isNightMode     = false;
    uint32_t     sampleRate      = 48000;
    uint32_t     lookaheadFrames = 96;
    uint32_t     xfadeFrames     = 720;
    uint32_t     xtcDelayFrames  = 10;
    uint32_t     bbeMidDelay     = 48;  // ~1.0 ms BBE Mid phase alignment
    uint32_t     bbeHighDelay    = 72;  // ~1.5 ms BBE High phase alignment (matches woofer group delay)
    // Jot / Stautner-Puckette 4x4 Hadamard Orthogonal FDN coprime delay lengths
    uint32_t     fdnDelay[4]     = { 347, 541, 757, 1013 };
    float        fdnFbGain       = 0.28f;
    float        fdnDamp         = 0.38f;

    BiquadCoeffs hpf{};
    BiquadCoeffs bassExtract{};
    BiquadCoeffs bassBandPass{};
    BiquadCoeffs eq[kOpenDolbyEqBands]{};
    BiquadCoeffs dialogue{};
    BiquadCoeffs sheenHp{};
    BiquadCoeffs focusNotch{};
    BiquadCoeffs focusLift{};
    BiquadCoeffs sideHrtfDip{};
    BiquadCoeffs sideHrtfPeak{};
    BiquadCoeffs binauralLp{};    // <900 Hz head-shadow LP for Headphone:X crossfeed
    // Audyssey Dynamic EQ (Fletcher-Munson equal-loudness low/high contour)
    BiquadCoeffs dynEqLow{};      // ~95 Hz bass warmth for low-level listening
    BiquadCoeffs dynEqHigh{};     // ~9.5 kHz air clarity for low-level listening
    // ITU-R BS.1770 K-Weighting perceptual loudness sidechain (Head Shelf + RLB HPF)
    BiquadCoeffs kWeightShelf{};
    BiquadCoeffs kWeightRlb{};
    bool         bbeEnabled      = false;
    // Apple-style Dynamic Sliding HPF Excursion Limiter (TPT SVF) + Voice-Coil Thermal Protector
    bool         slidingHpfEnabled = false;
    float        svfGMin           = 0.0f;
    float        svfGMax           = 0.0f;
    float        exSubLpCoef       = 0.02f;
    float        exAtkCoef         = 0.004f;
    float        exRelCoef         = 0.00017f;
    bool         thermalEnabled    = false;
    float        thermalCoef       = 0.000005f;

    BiquadCoeffs xoverLowLp{};
    BiquadCoeffs xoverLowHp{};
    BiquadCoeffs xoverHighLp{};
    BiquadCoeffs xoverHighHp{};

    float        preampGain      = 1.0f;
    float        bassMix         = 0.0f;
    float        sheenMix        = 0.0f;
    float        defAmount       = 0.0f;
    float        defFastAtk      = 0.01f;
    float        defSlowAtk      = 0.0006f;
    float        crystalAmount   = 0.0f; // Creative SBX Crystalizer full-band transient punch
    float        tubeAmount      = 0.0f; // ViPER AnalogX even-harmonic warmth
    float        centerDlgGain   = 0.0f; // Waves MaxxDialog center-channel vocal boost
    float        crystFastAtk    = 0.008f;
    float        crystSlowAtk    = 0.00045f;
    float        sideGain        = 1.0f;
    float        xtcAmount       = 0.0f;
    float        binauralMix     = 0.0f; // DTS Headphone:X binaural crossfeed mix
    float        allPassCoef1    = 0.45f;
    float        allPassCoef2    = 0.32f;
    float        ambienceMix     = 0.0f;
    float        levelerAmount   = 0.0f;

    float        lowAtk = 0.002f,  lowRel = 0.00015f;
    float        midAtk = 0.001f,  midRel = 0.00008f;
    float        hiAtk  = 0.004f,  hiRel  = 0.00025f;
    float        drcSlew    = 0.0004f;
    float        limAttack  = 0.08f;
    float        limRelease = 0.00025f;
};

struct EndpointRuntimeState {
    BiquadState    hpf[2]{};
    TptSvfState    svfHpf[2]{};
    float          exSubLp     = 0.0f;
    float          exEnv       = 0.0f;
    float          exSlide     = 0.0f;
    float          thermalPow  = 0.0f;
    float          thermalGain = 1.0f;
    BiquadState    bassLp{};
    BiquadState    bassBp{};
    BiquadState    eq[kOpenDolbyEqBands][2]{};
    BiquadState    dialogueMid{};         // Waves MaxxDialog center-only vocal filter
    float          tubeDcIn[2]  = { 0.0f, 0.0f };
    float          tubeDcOut[2] = { 0.0f, 0.0f };
    BiquadState    sheenHp[2]{};
    BiquadState    focusNotch[2]{};
    BiquadState    focusLift[2]{};
    BiquadState    sideHrtfDip{};
    BiquadState    sideHrtfPeak{};
    BiquadState    binauralLp[2]{};
    BiquadState    dynEqLow[2]{};
    BiquadState    dynEqHigh[2]{};
    BiquadState    kWeightShelf[2]{};
    BiquadState    kWeightRlb[2]{};
    float          bbeMidBufL[kMaxBbeFrames]{};
    float          bbeMidBufR[kMaxBbeFrames]{};
    float          bbeHighBufL[kMaxBbeFrames]{};
    float          bbeHighBufR[kMaxBbeFrames]{};
    uint32_t       bbeWriteIdx = 0;

    float          defFastEnv[2]    = { 0.0f, 0.0f };
    float          defSlowEnv[2]    = { 0.0f, 0.0f };
    float          crystLowFast     = 0.0f;
    float          crystLowSlow     = 0.0f;
    float          crystMidFast     = 0.0f;
    float          crystMidSlow     = 0.0f;

    LR4FilterState xLowLp[2]{};
    LR4FilterState xLowHp[2]{};
    LR4FilterState xHighLp[2]{};
    LR4FilterState xHighHp[2]{};

    AllPass1State  sideAllPass1{};
    AllPass1State  sideAllPass2{};
    BandDrcState   drcLow{};
    BandDrcState   drcMid{};
    BandDrcState   drcHigh{};
    BandDrcState   drcSide{};

    float          wideRmsEnv   = 0.02f;
    float          peakGain     = 1.0f;
    float          chLimGain[2] = { 1.0f, 1.0f };
    uint32_t       compiledSr   = 0;
    uint32_t       lastGen      = 0;
    uint32_t       xfadeRem     = 0;
    uint32_t       xfadeTotal   = 1;
    uint32_t       silentBlocks = 0;

    float          curPreamp    = 1.0f;
    float          curBassMix   = 0.0f;
    float          curSideGain  = 1.0f;
    float          curXtcAmt    = 0.0f;
    float          curAmbMix    = 0.0f;
    float          curLeveler   = 0.0f;
    float          curCrystal   = 0.0f;
    float          curTube      = 0.0f;

    float          laBufL[kMaxLookaheadFrames]{};
    float          laBufR[kMaxLookaheadFrames]{};
    uint32_t       laWriteIdx = 0;

    float          xtcBufL[kMaxXtcFrames]{};
    float          xtcBufR[kMaxXtcFrames]{};
    uint32_t       xtcWriteIdx = 0;

    float          fdnBuf[4][kMaxFdnFrames]{};
    float          fdnLp[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    uint32_t       fdnIdx[4] = { 0, 0, 0, 0 };

    void reset();
};

// A-Volute Nahimic-style Microphone Input DSP (Noise Gate + Voice Clarity + Speech Stabilizer)
struct CompiledMicBank {
    bool         enabled       = false;
    uint32_t     sampleRate    = 48000;
    float        gateOpenThr   = 0.012f;
    float        gateCloseThr  = 0.007f;
    float        gateFloorGain = 0.08f; // ~ -22 dB floor attenuation when silent
    uint32_t     gateHoldFrames = 9600; // ~200 ms hold so words never chop
    float        gateAtk       = 0.007f;
    float        gateRel       = 0.00012f;
    float        clarityAmount = 0.0f;
    BiquadCoeffs micHpf{};       // 120 Hz rumble/fan cut
    BiquadCoeffs vocalBell{};    // 2.6 kHz voice clarity
    BiquadCoeffs deEss{};        // 7.2 kHz soft sibilance control
};

struct MicRuntimeState {
    BiquadState hpf[2]{};
    BiquadState vocal[2]{};
    BiquadState deEss[2]{};
    float       env        = 0.0f;
    float       gateGain   = 1.0f;
    uint32_t    holdRem    = 0;
    BandDrcState speechDrc{};
    uint32_t    compiledSr = 0;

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
    void resetMic(uint32_t sampleRate, bool isExternal = false);
    void processOutput(bool isExternal,
                       float *interleavedSamples,
                       uint32_t numFrames,
                       uint32_t numChannels,
                       uint32_t sampleRate);
    void processInput(bool isExternal,
                      float *interleavedSamples,
                      uint32_t numFrames,
                      uint32_t numChannels,
                      uint32_t sampleRate);

    uint64_t speakerFrames() const   { return __atomic_load_n(&mSpeakerFrames, __ATOMIC_RELAXED); }
    uint64_t headphoneFrames() const { return __atomic_load_n(&mHeadphoneFrames, __ATOMIC_RELAXED); }
    uint64_t micFrames() const       { return __atomic_load_n(&mMicFrames, __ATOMIC_RELAXED); }
    uint32_t lastSampleRate() const  { return __atomic_load_n(&mLastSampleRate, __ATOMIC_RELAXED); }

private:
    static void compileEndpoint(const OpenDolbyEndpointConfig &cfg, bool isHeadphone, uint32_t sr, uint32_t gen, CompiledEndpointBank &out);
    static void compileMic(const OpenDolbyMicConfig &cfg, uint32_t sr, CompiledMicBank &out);
    static BiquadCoeffs makeHighPass(float fc, float q, float sr);
    static BiquadCoeffs makeLowPass(float fc, float q, float sr);
    static BiquadCoeffs makeBandPass(float fc, float q, float sr);
    static BiquadCoeffs makeLowShelf(float fc, float slope, float gainDb, float sr);
    static BiquadCoeffs makeHighShelf(float fc, float slope, float gainDb, float sr);
    static BiquadCoeffs makePeakingEq(float fc, float q, float gainDb, float sr);

    void recompileLocked(uint32_t spkSr, uint32_t hpSr, uint32_t intMicSr, uint32_t extMicSr);

    OpenDolbyConfig      mConfig{};
    CompiledEndpointBank mSpkBanks[2]{};
    CompiledEndpointBank mHpBanks[2]{};
    CompiledMicBank      mIntMicBanks[2]{};
    CompiledMicBank      mExtMicBanks[2]{};
    volatile uint32_t    mSpkActive    = 0;
    volatile uint32_t    mHpActive     = 0;
    volatile uint32_t    mIntMicActive = 0;
    volatile uint32_t    mExtMicActive = 0;
    uint32_t             mGenSeq    = 1;

    EndpointRuntimeState mSpkState{};
    EndpointRuntimeState mHpState{};
    MicRuntimeState      mIntMicState{};
    MicRuntimeState      mExtMicState{};

    volatile uint64_t    mSpeakerFrames   = 0;
    volatile uint64_t    mHeadphoneFrames = 0;
    volatile uint64_t    mMicFrames       = 0;
    volatile uint32_t    mLastSampleRate  = 48000;
};

} // namespace OpenDolby

#endif // OPENDOLBY_DSP_HPP
