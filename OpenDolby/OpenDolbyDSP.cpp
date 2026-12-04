//
//  OpenDolbyDSP.cpp
//  OpenDolby (v8 — Dolby DAX3 + Boom 3D + DTS/SRS + Creative SBX + Nahimic Mic)
//

#include "OpenDolbyDSP.hpp"

namespace OpenDolby {

static constexpr float kEqFreqs[kOpenDolbyEqBands] = {
    31.0f, 62.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f
};

void EndpointRuntimeState::reset() {
    for (int c = 0; c < 2; ++c) {
        hpf[c].reset();
        svfHpf[c].reset();
        tubeDcIn[c]  = 0.0f;
        tubeDcOut[c] = 0.0f;
        sheenHp[c].reset();
        focusNotch[c].reset();
        focusLift[c].reset();
        binauralLp[c].reset();
        dynEqLow[c].reset();
        dynEqHigh[c].reset();
        kWeightShelf[c].reset();
        kWeightRlb[c].reset();
        defFastEnv[c] = 0.0f;
        defSlowEnv[c] = 0.0f;
        xLowLp[c].reset();
        xLowHp[c].reset();
        xHighLp[c].reset();
        xHighHp[c].reset();
        chLimGain[c] = 1.0f;
        for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
            eq[b][c].reset();
        }
    }
    exSubLp = 0.0f;
    exEnv = 0.0f;
    exSlide = 0.0f;
    thermalPow = 0.0f;
    thermalGain = 1.0f;
    dialogueMid.reset();
    bassLp.reset();
    bassBp.reset();
    sideAllPass1.reset();
    sideAllPass2.reset();
    sideHrtfDip.reset();
    sideHrtfPeak.reset();
    crystLowFast = crystLowSlow = 0.0f;
    crystMidFast = crystMidSlow = 0.0f;
    drcLow.reset();
    drcMid.reset();
    drcHigh.reset();
    drcSide.reset();
    wideRmsEnv   = 0.02f;
    peakGain     = 1.0f;
    xfadeRem     = 0;
    silentBlocks = 0;
    laWriteIdx   = 0;
    xtcWriteIdx  = 0;
    bbeWriteIdx  = 0;
    for (int k = 0; k < 4; ++k) {
        fdnLp[k]  = 0.0f;
        fdnIdx[k] = 0u;
        for (uint32_t i = 0; i < kMaxFdnFrames; ++i) fdnBuf[k][i] = 0.0f;
    }
    for (uint32_t i = 0; i < kMaxLookaheadFrames; ++i) { laBufL[i] = laBufR[i] = 0.0f; }
    for (uint32_t i = 0; i < kMaxXtcFrames; ++i)       { xtcBufL[i] = xtcBufR[i] = 0.0f; }
    for (uint32_t i = 0; i < kMaxBbeFrames; ++i)       { bbeMidBufL[i] = bbeMidBufR[i] = bbeHighBufL[i] = bbeHighBufR[i] = 0.0f; }
}

void MicRuntimeState::reset() {
    for (int c = 0; c < 2; ++c) {
        hpf[c].reset();
        vocal[c].reset();
        deEss[c].reset();
    }
    env      = 0.0f;
    gateGain = 1.0f;
    holdRem  = 0;
    speechDrc.reset();
}

DspProcessor::DspProcessor() {
    fillDefaultConfig(mConfig, kOpenDolbyPresetDynamic);
    recompileLocked(48000, 48000, 48000, 48000);
}

void DspProcessor::fillPresetEndpoint(OpenDolbyEndpointConfig &ep, OpenDolbyPresetId preset, bool isHeadphone) {
    for (uint32_t i = 0; i < kOpenDolbyEqBands; ++i) ep.eqTenthsDb[i] = 0;
    ep.presetId          = static_cast<uint8_t>(preset);
    ep.hpfHz             = isHeadphone ? 0u : 80u;
    ep.preampTenthsDb    = 0;
    ep.crystalizer       = 0u;
    ep.binauralCrossfeed = isHeadphone ? 25u : 0u;
    ep.tubeWarmth        = 0u;
    ep.reserved[0] = ep.reserved[1] = ep.reserved[2] = 0u;

    switch (preset) {
        case kOpenDolbyPresetFlat:
            ep.enabled           = isHeadphone ? 0u : 1u;
            ep.hpfHz             = 0u;
            ep.bassEnhance       = 0u;
            ep.stereoWidth       = 50u;
            ep.dialogueEnhance   = 0u;
            ep.volumeLeveler     = 0u;
            ep.crystalizer       = 0u;
            ep.binauralCrossfeed = 0u;
            break;

        case kOpenDolbyPresetDynamic: {
            static constexpr int16_t kSpk[10] = { 0, 20, 45, 20, -10, -15, 15, 30, 35, 25 };
            static constexpr int16_t kHp[10]  = { 15, 20, 15, 0, 0, 0, 10, 15, 20, 15 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled         = 1u;
            ep.bassEnhance     = isHeadphone ? 20u : 45u;
            ep.stereoWidth     = isHeadphone ? 60u : 74u;
            ep.dialogueEnhance = isHeadphone ? 15u : 30u;
            ep.volumeLeveler   = isHeadphone ? 25u : 55u;
            ep.crystalizer     = isHeadphone ? 25u : 45u;
            ep.tubeWarmth      = isHeadphone ? 15u : 22u;
            break;
        }

        case kOpenDolbyPresetGaming: {
            static constexpr int16_t kSpk[10] = { 0, 25, 50, 15, -15, -5, 35, 45, 40, 25 };
            static constexpr int16_t kHp[10]  = { 20, 25, 15, -5, -5, 5, 25, 35, 30, 15 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled           = 1u;
            ep.bassEnhance       = isHeadphone ? 25u : 50u;
            ep.stereoWidth       = isHeadphone ? 70u : 85u;
            ep.dialogueEnhance   = isHeadphone ? 30u : 45u;
            ep.volumeLeveler     = isHeadphone ? 35u : 60u;
            ep.crystalizer       = isHeadphone ? 40u : 60u;
            ep.binauralCrossfeed = isHeadphone ? 45u : 0u;
            break;
        }

        case kOpenDolbyPresetMovie: {
            static constexpr int16_t kSpk[10] = { 0, 30, 55, 25, -5, 10, 35, 30, 25, 20 };
            static constexpr int16_t kHp[10]  = { 25, 30, 20, 5, 0, 10, 25, 20, 15, 10 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled           = 1u;
            ep.bassEnhance       = isHeadphone ? 30u : 55u;
            ep.stereoWidth       = isHeadphone ? 68u : 82u;
            ep.dialogueEnhance   = isHeadphone ? 35u : 50u;
            ep.volumeLeveler     = isHeadphone ? 40u : 65u;
            ep.crystalizer       = isHeadphone ? 30u : 45u;
            ep.binauralCrossfeed = isHeadphone ? 40u : 0u;
            ep.tubeWarmth        = isHeadphone ? 15u : 25u;
            break;
        }

        case kOpenDolbyPresetMusic: {
            static constexpr int16_t kSpk[10] = { 0, 15, 35, 15, -5, -10, 10, 20, 30, 25 };
            static constexpr int16_t kHp[10]  = { 10, 15, 10, 0, 0, 0, 5, 10, 15, 10 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled           = 1u;
            ep.bassEnhance       = isHeadphone ? 10u : 35u;
            ep.stereoWidth       = isHeadphone ? 55u : 66u;
            ep.dialogueEnhance   = 10u;
            ep.volumeLeveler     = isHeadphone ? 15u : 35u;
            ep.crystalizer       = isHeadphone ? 30u : 50u;
            ep.binauralCrossfeed = isHeadphone ? 20u : 0u;
            ep.tubeWarmth        = isHeadphone ? 25u : 38u;
            break;
        }

        case kOpenDolbyPresetVoice: {
            static constexpr int16_t kSpk[10] = { -40, -30, -10, 0, 15, 30, 45, 35, 10, 0 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = kSpk[i];
            ep.enabled           = 1u;
            ep.hpfHz             = isHeadphone ? 60u : 100u;
            ep.bassEnhance       = 0u;
            ep.stereoWidth       = 50u;
            ep.dialogueEnhance   = 65u;
            ep.volumeLeveler     = 55u;
            ep.crystalizer       = 15u;
            ep.binauralCrossfeed = 0u;
            break;
        }

        case kOpenDolbyPresetScout: {
            // Creative Sound Blaster Scout Mode: cut low rumble, spotlight 1.5-8 kHz footsteps & reloads
            static constexpr int16_t kScout[10] = { -60, -50, -30, -10, 5, 30, 55, 65, 45, 15 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = kScout[i];
            ep.enabled           = 1u;
            ep.hpfHz             = isHeadphone ? 110u : 135u;
            ep.bassEnhance       = 0u;
            ep.stereoWidth       = isHeadphone ? 78u : 88u;
            ep.dialogueEnhance   = 75u;
            ep.volumeLeveler     = 80u;
            ep.crystalizer       = 75u;
            ep.binauralCrossfeed = isHeadphone ? 50u : 0u;
            break;
        }

        case kOpenDolbyPresetNight: {
            // Creative Smart Volume Night Mode: flatten loud explosions, keep quiet dialogue crystal clear
            static constexpr int16_t kNight[10] = { -35, -25, -5, 5, 10, 20, 40, 35, 15, 5 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = kNight[i];
            ep.enabled           = 1u;
            ep.hpfHz             = isHeadphone ? 50u : 95u;
            ep.bassEnhance       = 15u;
            ep.stereoWidth       = isHeadphone ? 56u : 64u;
            ep.dialogueEnhance   = 60u;
            ep.volumeLeveler     = 90u;
            ep.crystalizer       = 20u;
            ep.binauralCrossfeed = isHeadphone ? 25u : 0u;
    ep.tubeWarmth        = 0u;
    ep.reserved[0] = ep.reserved[1] = ep.reserved[2] = 0u;
            break;
        }

        case kOpenDolbyPresetCustom:
        default:
            ep.enabled           = isHeadphone ? 0u : 1u;
            ep.bassEnhance       = 0u;
            ep.stereoWidth       = 50u;
            ep.dialogueEnhance   = 0u;
            ep.volumeLeveler     = 0u;
            ep.crystalizer       = 0u;
            ep.binauralCrossfeed = 0u;
            break;
    }
}

void DspProcessor::fillDefaultConfig(OpenDolbyConfig &cfg, OpenDolbyPresetId spkPreset) {
    cfg.magic   = kOpenDolbyConfigMagic;
    cfg.version = kOpenDolbyConfigVersion;
    fillPresetEndpoint(cfg.speaker, spkPreset, false);
    fillPresetEndpoint(cfg.headphone, spkPreset, true);
    cfg.headphone.enabled = 1u; // Every active endpoint defaults to Dynamic unless overridden by NVRAM
    cfg.mic.enabled       = 1u; // Nahimic-style gentle mic noise gate + clarity enabled by default
    cfg.mic.noiseGate     = 45u;
    cfg.mic.voiceClarity  = 40u;
    cfg.mic.reserved      = 0u;
}

bool DspProcessor::validateConfig(const OpenDolbyConfig &cfg) {
    return (cfg.magic == kOpenDolbyConfigMagic && cfg.version == kOpenDolbyConfigVersion);
}

BiquadCoeffs DspProcessor::makeHighPass(float fc, float q, float sr) {
    BiquadCoeffs c{};
    if (fc <= 5.0f || fc >= sr * 0.45f) return c;
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = sn / (2.0f * q);
    const float a0Inv = 1.0f / (1.0f + alpha);
    c.b0 =  ((1.0f + cs) * 0.5f) * a0Inv;
    c.b1 = -(1.0f + cs) * a0Inv;
    c.b2 =  c.b0;
    c.a1 = (-2.0f * cs) * a0Inv;
    c.a2 = (1.0f - alpha) * a0Inv;
    c.active = true;
    return c;
}

BiquadCoeffs DspProcessor::makeLowPass(float fc, float q, float sr) {
    BiquadCoeffs c{};
    if (fc <= 5.0f || fc >= sr * 0.45f) return c;
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = sn / (2.0f * q);
    const float a0Inv = 1.0f / (1.0f + alpha);
    c.b0 = ((1.0f - cs) * 0.5f) * a0Inv;
    c.b1 = (1.0f - cs) * a0Inv;
    c.b2 = c.b0;
    c.a1 = (-2.0f * cs) * a0Inv;
    c.a2 = (1.0f - alpha) * a0Inv;
    c.active = true;
    return c;
}

BiquadCoeffs DspProcessor::makeBandPass(float fc, float q, float sr) {
    BiquadCoeffs c{};
    if (fc <= 5.0f || fc >= sr * 0.45f) return c;
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = sn / (2.0f * q);
    const float a0Inv = 1.0f / (1.0f + alpha);
    c.b0 =  alpha * a0Inv;
    c.b1 =  0.0f;
    c.b2 = -alpha * a0Inv;
    c.a1 = (-2.0f * cs) * a0Inv;
    c.a2 = (1.0f - alpha) * a0Inv;
    c.active = true;
    return c;
}

BiquadCoeffs DspProcessor::makeLowShelf(float fc, float slope, float gainDb, float sr) {
    BiquadCoeffs c{};
    if (kAbs(gainDb) < 0.05f || fc <= 5.0f || fc >= sr * 0.45f) return c;
    const float A = kDbToLinear(gainDb * 0.5f);
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = (sn * 0.5f) * kSqrt((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
    const float twoSqrtAAlpha = 2.0f * kSqrt(A) * alpha;
    const float a0 = (A + 1.0f) + (A - 1.0f) * cs + twoSqrtAAlpha;
    const float a0Inv = 1.0f / a0;
    c.b0 = (A * ((A + 1.0f) - (A - 1.0f) * cs + twoSqrtAAlpha)) * a0Inv;
    c.b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cs)) * a0Inv;
    c.b2 = (A * ((A + 1.0f) - (A - 1.0f) * cs - twoSqrtAAlpha)) * a0Inv;
    c.a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cs)) * a0Inv;
    c.a2 = ((A + 1.0f) + (A - 1.0f) * cs - twoSqrtAAlpha) * a0Inv;
    c.active = true;
    return c;
}

BiquadCoeffs DspProcessor::makeHighShelf(float fc, float slope, float gainDb, float sr) {
    BiquadCoeffs c{};
    if (kAbs(gainDb) < 0.05f || fc <= 5.0f || fc >= sr * 0.45f) return c;
    const float A = kDbToLinear(gainDb * 0.5f);
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = (sn * 0.5f) * kSqrt((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
    const float twoSqrtAAlpha = 2.0f * kSqrt(A) * alpha;
    const float a0 = (A + 1.0f) - (A - 1.0f) * cs + twoSqrtAAlpha;
    const float a0Inv = 1.0f / a0;
    c.b0 = (A * ((A + 1.0f) + (A - 1.0f) * cs + twoSqrtAAlpha)) * a0Inv;
    c.b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cs)) * a0Inv;
    c.b2 = (A * ((A + 1.0f) + (A - 1.0f) * cs - twoSqrtAAlpha)) * a0Inv;
    c.a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cs)) * a0Inv;
    c.a2 = ((A + 1.0f) - (A - 1.0f) * cs - twoSqrtAAlpha) * a0Inv;
    c.active = true;
    return c;
}

BiquadCoeffs DspProcessor::makePeakingEq(float fc, float q, float gainDb, float sr) {
    BiquadCoeffs c{};
    if (kAbs(gainDb) < 0.05f || fc <= 5.0f || fc >= sr * 0.45f) return c;
    const float A = kDbToLinear(gainDb * 0.5f);
    float sn = 0.0f, cs = 1.0f;
    kSinCos(kTwoPi * fc / sr, sn, cs);
    const float alpha = sn / (2.0f * q);
    const float a0Inv = 1.0f / (1.0f + alpha / A);
    c.b0 = (1.0f + alpha * A) * a0Inv;
    c.b1 = (-2.0f * cs) * a0Inv;
    c.b2 = (1.0f - alpha * A) * a0Inv;
    c.a1 = (-2.0f * cs) * a0Inv;
    c.a2 = (1.0f - alpha / A) * a0Inv;
    c.active = true;
    return c;
}

void DspProcessor::compileEndpoint(const OpenDolbyEndpointConfig &cfg, bool isHeadphone, uint32_t sr, uint32_t gen, CompiledEndpointBank &out) {
    const uint32_t safeSr = (sr >= 8000u) ? sr : 48000u;
    const float fs = static_cast<float>(safeSr);
    out = CompiledEndpointBank{};
    out.generation  = gen;
    out.enabled     = (cfg.enabled != 0);
    out.isNightMode = (cfg.presetId == kOpenDolbyPresetNight);
    out.sampleRate  = safeSr;
    if (!out.enabled) return;

    uint32_t la = safeSr / 500u;
    if (la < 16u) la = 16u;
    if (la >= kMaxLookaheadFrames) la = kMaxLookaheadFrames - 1u;
    out.lookaheadFrames = la;

    uint32_t xf = (safeSr * 15u) / 1000u;
    if (xf < 64u) xf = 64u;
    out.xfadeFrames = xf;

    // Speaker XTC (~0.21 ms) vs Headphone Binaural Crossfeed (~0.28 ms)
    uint32_t xtcD = isHeadphone ? ((safeSr * 28u) / 100000u) : (safeSr / 4800u);
    if (xtcD < 4u) xtcD = 4u;
    if (xtcD >= kMaxXtcFrames) xtcD = kMaxXtcFrames - 1u;
    out.xtcDelayFrames = xtcD;

    // BBE Sonic Maximizer group-delay alignment (speakers only):
    // Small drivers & crossover coils lag low frequencies by ~1-1.5 ms; aligning Mid (+1.0 ms)
    // and High (+1.5 ms) restores crisp transient phase coherence without coloration.
    out.bbeEnabled = (!isHeadphone && cfg.hpfHz >= 40u);
    uint32_t bMid  = safeSr / 1000u;         // 1.0 ms
    uint32_t bHigh = (safeSr * 15u) / 10000u; // 1.5 ms
    if (bMid >= kMaxBbeFrames) bMid = kMaxBbeFrames - 2u;
    if (bHigh >= kMaxBbeFrames) bHigh = kMaxBbeFrames - 1u;
    out.bbeMidDelay  = bMid;
    out.bbeHighDelay = bHigh;

    // Audyssey Dynamic EQ (Fletcher-Munson equal-loudness contour shelves)
    if (cfg.volumeLeveler > 10u) {
        out.dynEqLow  = makeLowShelf(95.0f, 0.75f, 3.8f, fs);
        out.dynEqHigh = makeHighShelf(9500.0f, 0.75f, 2.2f, fs);
    }

    // Jot / Gerzon 4x4 Hadamard FDN coprime delay lines (scaled to sampleRate)
    static constexpr uint32_t kFdnBase48k[4] = { 347u, 541u, 757u, 1013u };
    for (int k = 0; k < 4; ++k) {
        uint32_t d = static_cast<uint32_t>((static_cast<uint64_t>(kFdnBase48k[k]) * safeSr) / 48000ULL);
        if (d < 32u) d = 32u;
        if (d >= kMaxFdnFrames) d = kMaxFdnFrames - 1u;
        out.fdnDelay[k] = d;
    }
    out.fdnFbGain = 0.28f;
    out.fdnDamp   = 0.38f;

    // ITU-R BS.1770 K-Weighting perceptual loudness sidechain (+4 dB @ 1.5 kHz + RLB 38 Hz HPF)
    out.kWeightShelf = makeHighShelf(1500.0f, 0.7071f, 4.0f, fs);
    out.kWeightRlb   = makeHighPass(38.0f, 0.50f, fs);

    if (cfg.hpfHz >= 20u && cfg.hpfHz <= 300u) {
        out.hpf = makeHighPass(static_cast<float>(cfg.hpfHz), 0.70710678f, fs);
        if (!isHeadphone && cfg.hpfHz >= 40u) {
            // Apple-style Dynamic Sliding HPF (Cytomic TPT SVF):
            // Relaxes down to 0.75x hpfHz at low/mid levels for deeper real bass,
            // slides smoothly up to 1.85x hpfHz on heavy sub-bass to prevent cone bottoming.
            const float fcMin = kClamp(static_cast<float>(cfg.hpfHz) * 0.75f, 35.0f, 180.0f);
            const float fcMax = kClamp(static_cast<float>(cfg.hpfHz) * 1.85f, fcMin + 20.0f, 220.0f);
            float sMin = 0.0f, cMin = 1.0f, sMax = 0.0f, cMax = 1.0f;
            kSinCos(kPi * fcMin / fs, sMin, cMin);
            kSinCos(kPi * fcMax / fs, sMax, cMax);
            out.svfGMin           = sMin / (cMin > 1.0e-5f ? cMin : 1.0e-5f);
            out.svfGMax           = sMax / (cMax > 1.0e-5f ? cMax : 1.0e-5f);
            out.exSubLpCoef       = 1.0f - kExp(-kTwoPi * 150.0f / fs);
            out.exAtkCoef         = 1.0f - kExp(-1.0f / (fs * 0.005f));  // 5 ms attack
            out.exRelCoef         = 1.0f - kExp(-1.0f / (fs * 0.120f));  // 120 ms smooth release
            out.slidingHpfEnabled = true;

            // Apple speakersafetyd-inspired Open-Loop Voice-Coil Thermal Protector (~4 s power integrator)
            out.thermalEnabled    = true;
            out.thermalCoef       = 1.0f / (fs * 4.0f); // exact 4 s thermal time constant
        }
    }

    const float bassAmt = kClamp(static_cast<float>(cfg.bassEnhance) * 0.01f, 0.0f, 1.0f);
    out.bassMix = bassAmt * 0.36f;
    if (out.bassMix > 0.001f) {
        out.bassExtract  = makeLowPass(120.0f, 0.70710678f, fs);
        out.bassBandPass = makeBandPass(165.0f, 0.85f, fs);
    }

    for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
        const float dB = kClamp(static_cast<float>(cfg.eqTenthsDb[b]) * 0.1f, -12.0f, 12.0f);
        if (b == 0) {
            out.eq[b] = makeLowShelf(55.0f, 0.85f, dB, fs);
        } else if (b == kOpenDolbyEqBands - 1u) {
            out.eq[b] = makeHighShelf(11000.0f, 0.85f, dB, fs);
        } else {
            out.eq[b] = makePeakingEq(kEqFreqs[b], 1.414f, dB, fs);
        }
    }

    const float dlgDb = kClamp(static_cast<float>(cfg.dialogueEnhance) * 0.052f, 0.0f, 5.2f);
    out.dialogue      = makePeakingEq(2400.0f, 0.85f, dlgDb, fs);
    out.centerDlgGain = kClamp(static_cast<float>(cfg.dialogueEnhance) * 0.0022f, 0.0f, 0.22f);
    out.tubeAmount    = kClamp(static_cast<float>(cfg.tubeWarmth) * 0.0028f, 0.0f, 0.28f);

    const float fidelityDrive = kClamp((static_cast<float>(cfg.dialogueEnhance) * 0.5f +
                                        static_cast<float>(cfg.bassEnhance) * 0.3f) * 0.01f, 0.0f, 1.0f);
    out.sheenMix   = fidelityDrive * 0.045f;
    out.defAmount  = kClamp(static_cast<float>(cfg.dialogueEnhance) * 0.0085f, 0.0f, 0.85f);
    out.defFastAtk = 1.0f - kExp(-1.0f / (fs * 0.002f));
    out.defSlowAtk = 1.0f - kExp(-1.0f / (fs * 0.035f));
    if (out.sheenMix > 0.001f || out.defAmount > 0.01f) {
        out.sheenHp = makeHighPass(4200.0f, 0.70710678f, fs);
    }

    // Creative SBX Crystalizer full-band transient expander
    out.crystalAmount = kClamp(static_cast<float>(cfg.crystalizer) * 0.01f, 0.0f, 1.0f);
    out.crystFastAtk  = 1.0f - kExp(-1.0f / (fs * 0.0025f)); // 2.5 ms attack
    out.crystSlowAtk  = 1.0f - kExp(-1.0f / (fs * 0.045f));  // 45 ms baseline

    // DTS/SRS FOCUS vertical elevation HRTF (speakers only)
    if (!isHeadphone && cfg.hpfHz >= 40u && cfg.stereoWidth > 50u) {
        const float focusScale = kClamp(static_cast<float>(cfg.stereoWidth - 50u) / 50.0f, 0.0f, 1.0f);
        out.focusNotch = makePeakingEq(4500.0f, 2.2f, -1.1f * focusScale, fs);
        out.focusLift  = makePeakingEq(7600.0f, 1.8f, +2.4f * focusScale, fs);
    }

    // DTS/SRS TruSurround lateral HRTF on Side channel
    if (cfg.stereoWidth > 52u) {
        const float sScale = kClamp(static_cast<float>(cfg.stereoWidth - 50u) / 50.0f, 0.0f, 1.0f);
        out.sideHrtfDip  = makePeakingEq(1250.0f, 1.3f, -2.2f * sScale, fs);
        out.sideHrtfPeak = makePeakingEq(3400.0f, 1.4f, +3.0f * sScale, fs);
    }

    // DTS Headphone:X binaural crossfeed (headphones only)
    if (isHeadphone && cfg.binauralCrossfeed > 0u) {
        out.binauralMix = kClamp(static_cast<float>(cfg.binauralCrossfeed) * 0.0032f, 0.0f, 0.32f);
        out.binauralLp  = makeLowPass(900.0f, 0.70710678f, fs);
    }

    out.xoverLowLp  = makeLowPass(250.0f, 0.70710678f, fs);
    out.xoverLowHp  = makeHighPass(250.0f, 0.70710678f, fs);
    out.xoverHighLp = makeLowPass(3500.0f, 0.70710678f, fs);
    out.xoverHighHp = makeHighPass(3500.0f, 0.70710678f, fs);

    float maxBoostDb = 0.0f;
    for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
        const float dB = static_cast<float>(cfg.eqTenthsDb[b]) * 0.1f;
        if (dB > maxBoostDb) maxBoostDb = dB;
    }
    maxBoostDb += dlgDb * 0.45f;
    const float autoHeadroomDb = -kClamp(maxBoostDb * 0.52f, 0.0f, 4.5f);
    const float preampDb = kClamp(static_cast<float>(cfg.preampTenthsDb) * 0.1f + autoHeadroomDb, -15.0f, 12.0f);
    out.preampGain = kDbToLinear(preampDb);

    const float wNorm = (cfg.stereoWidth > 50u) ? (static_cast<float>(cfg.stereoWidth - 50u) / 50.0f) : 0.0f;
    out.sideGain     = (cfg.stereoWidth <= 50u)
                         ? (static_cast<float>(cfg.stereoWidth) * 0.02f)
                         : (1.0f + wNorm * 1.45f);
    out.xtcAmount    = isHeadphone ? 0.0f : (wNorm * 0.40f);
    out.allPassCoef1 = (wNorm > 0.05f) ? (0.35f + wNorm * 0.20f) : 0.0f;
    out.allPassCoef2 = (wNorm > 0.20f) ? (0.24f + wNorm * 0.16f) : 0.0f;
    out.ambienceMix  = wNorm * 0.22f;

    out.levelerAmount = kClamp(static_cast<float>(cfg.volumeLeveler) * 0.01f, 0.0f, 1.0f);
    out.lowAtk  = 1.0f - kExp(-1.0f / (fs * 0.012f));
    out.lowRel  = 1.0f - kExp(-1.0f / (fs * 0.160f));
    out.midAtk  = 1.0f - kExp(-1.0f / (fs * 0.045f));
    out.midRel  = 1.0f - kExp(-1.0f / (fs * 0.380f));
    out.hiAtk   = 1.0f - kExp(-1.0f / (fs * 0.008f));
    out.hiRel   = 1.0f - kExp(-1.0f / (fs * 0.110f));
    out.drcSlew = 1.0f - kExp(-1.0f / (fs * 0.060f));

    out.limAttack  = 1.0f - kExp(-1.0f / (fs * 0.0004f));
    out.limRelease = 1.0f - kExp(-1.0f / (fs * 0.095f));
}

void DspProcessor::compileMic(const OpenDolbyMicConfig &cfg, uint32_t sr, CompiledMicBank &out) {
    const uint32_t safeSr = (sr >= 8000u) ? sr : 48000u;
    const float fs = static_cast<float>(safeSr);
    out = CompiledMicBank{};
    out.enabled    = (cfg.enabled != 0);
    out.sampleRate = safeSr;
    if (!out.enabled) return;

    // Gate threshold scales smoothly from -54 dBFS (0.002) to -30 dBFS (0.032)
    const float ng = kClamp(static_cast<float>(cfg.noiseGate) * 0.01f, 0.0f, 1.0f);
    out.gateOpenThr    = (ng > 0.01f) ? (0.002f + ng * 0.026f) : 0.0f;
    out.gateCloseThr   = out.gateOpenThr * 0.62f; // Hysteresis prevents chattering
    out.gateFloorGain  = 1.0f - ng * 0.92f;       // Up to -22 dB quiet-floor suppression
    out.gateHoldFrames = safeSr / 5u;             // 200 ms hold time
    out.gateAtk        = 1.0f - kExp(-1.0f / (fs * 0.003f)); // 3 ms instant voice open
    out.gateRel        = 1.0f - kExp(-1.0f / (fs * 0.180f)); // 180 ms smooth close

    const float vc = kClamp(static_cast<float>(cfg.voiceClarity) * 0.01f, 0.0f, 1.0f);
    out.clarityAmount = vc;
    if (vc > 0.01f) {
        out.micHpf    = makeHighPass(115.0f, 0.70710678f, fs);
        out.vocalBell = makePeakingEq(2600.0f, 1.1f, vc * 4.0f, fs);
        out.deEss     = makePeakingEq(7200.0f, 1.6f, -vc * 2.0f, fs);
    }
}

void DspProcessor::recompileLocked(uint32_t spkSr, uint32_t hpSr, uint32_t intMicSr, uint32_t extMicSr) {
    const uint32_t gen = ++mGenSeq;
    const uint32_t nextSpk = (__atomic_load_n(&mSpkActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileEndpoint(mConfig.speaker, false, spkSr, gen, mSpkBanks[nextSpk]);
    __atomic_store_n(&mSpkActive, nextSpk, __ATOMIC_RELEASE);

    const uint32_t nextHp = (__atomic_load_n(&mHpActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileEndpoint(mConfig.headphone, true, hpSr, gen, mHpBanks[nextHp]);
    __atomic_store_n(&mHpActive, nextHp, __ATOMIC_RELEASE);

    const uint32_t nextIntMic = (__atomic_load_n(&mIntMicActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileMic(mConfig.mic, intMicSr, mIntMicBanks[nextIntMic]);
    __atomic_store_n(&mIntMicActive, nextIntMic, __ATOMIC_RELEASE);

    const uint32_t nextExtMic = (__atomic_load_n(&mExtMicActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileMic(mConfig.mic, extMicSr, mExtMicBanks[nextExtMic]);
    __atomic_store_n(&mExtMicActive, nextExtMic, __ATOMIC_RELEASE);
}

void DspProcessor::setConfig(const OpenDolbyConfig &cfg) {
    if (!validateConfig(cfg)) return;
    mConfig = cfg;
    const uint32_t spkSr    = mSpkState.compiledSr    ? mSpkState.compiledSr    : 48000u;
    const uint32_t hpSr     = mHpState.compiledSr     ? mHpState.compiledSr     : 48000u;
    const uint32_t intMicSr = mIntMicState.compiledSr ? mIntMicState.compiledSr : 48000u;
    const uint32_t extMicSr = mExtMicState.compiledSr ? mExtMicState.compiledSr : 48000u;
    recompileLocked(spkSr, hpSr, intMicSr, extMicSr);
}

void DspProcessor::getConfig(OpenDolbyConfig &outCfg) const {
    outCfg = mConfig;
}

void DspProcessor::applyPreset(bool isHeadphone, OpenDolbyPresetId preset) {
    if (isHeadphone) {
        fillPresetEndpoint(mConfig.headphone, preset, true);
    } else {
        fillPresetEndpoint(mConfig.speaker, preset, false);
    }
    const uint32_t spkSr    = mSpkState.compiledSr    ? mSpkState.compiledSr    : 48000u;
    const uint32_t hpSr     = mHpState.compiledSr     ? mHpState.compiledSr     : 48000u;
    const uint32_t intMicSr = mIntMicState.compiledSr ? mIntMicState.compiledSr : 48000u;
    const uint32_t extMicSr = mExtMicState.compiledSr ? mExtMicState.compiledSr : 48000u;
    recompileLocked(spkSr, hpSr, intMicSr, extMicSr);
}

void DspProcessor::resetEndpoint(bool isExternal, uint32_t sampleRate) {
    const uint32_t sr = (sampleRate >= 8000u) ? sampleRate : 48000u;
    const uint32_t gen = ++mGenSeq;
    if (isExternal) {
        mHpState.reset();
        mHpState.compiledSr = sr;
        const uint32_t nextHp = (__atomic_load_n(&mHpActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
        compileEndpoint(mConfig.headphone, true, sr, gen, mHpBanks[nextHp]);
        mHpState.lastGen     = gen;
        mHpState.curPreamp   = mHpBanks[nextHp].preampGain;
        mHpState.curBassMix  = mHpBanks[nextHp].bassMix;
        mHpState.curSideGain = mHpBanks[nextHp].sideGain;
        mHpState.curXtcAmt   = mHpBanks[nextHp].xtcAmount;
        mHpState.curAmbMix   = mHpBanks[nextHp].ambienceMix;
        mHpState.curLeveler  = mHpBanks[nextHp].levelerAmount;
        mHpState.curCrystal  = mHpBanks[nextHp].crystalAmount;
        mHpState.curTube     = mHpBanks[nextHp].tubeAmount;
        __atomic_store_n(&mHpActive, nextHp, __ATOMIC_RELEASE);
    } else {
        mSpkState.reset();
        mSpkState.compiledSr = sr;
        const uint32_t nextSpk = (__atomic_load_n(&mSpkActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
        compileEndpoint(mConfig.speaker, false, sr, gen, mSpkBanks[nextSpk]);
        mSpkState.lastGen     = gen;
        mSpkState.curPreamp   = mSpkBanks[nextSpk].preampGain;
        mSpkState.curBassMix  = mSpkBanks[nextSpk].bassMix;
        mSpkState.curSideGain = mSpkBanks[nextSpk].sideGain;
        mSpkState.curXtcAmt   = mSpkBanks[nextSpk].xtcAmount;
        mSpkState.curAmbMix   = mSpkBanks[nextSpk].ambienceMix;
        mSpkState.curLeveler  = mSpkBanks[nextSpk].levelerAmount;
        mSpkState.curCrystal  = mSpkBanks[nextSpk].crystalAmount;
        mSpkState.curTube     = mSpkBanks[nextSpk].tubeAmount;
        __atomic_store_n(&mSpkActive, nextSpk, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&mLastSampleRate, sr, __ATOMIC_RELAXED);
}

void DspProcessor::resetMic(uint32_t sampleRate, bool isExternal) {
    const uint32_t sr = (sampleRate >= 8000u) ? sampleRate : 48000u;
    MicRuntimeState &st = isExternal ? mExtMicState : mIntMicState;
    st.reset();
    st.compiledSr = sr;
    volatile uint32_t *activePtr = isExternal ? &mExtMicActive : &mIntMicActive;
    CompiledMicBank *banks       = isExternal ? mExtMicBanks   : mIntMicBanks;
    const uint32_t nextSlot = (__atomic_load_n(activePtr, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileMic(mConfig.mic, sr, banks[nextSlot]);
    __atomic_store_n(activePtr, nextSlot, __ATOMIC_RELEASE);
}

static inline float updateBandDrc(BandDrcState &bs, float p, float atk, float rel,
                                  float slew, float targetRms, float minGain, float maxGain,
                                  float amount) {
    const float ec = (p > bs.rmsEnv) ? atk : rel;
    bs.rmsEnv += ec * (p - bs.rmsEnv);
    const float rms = kSqrt(bs.rmsEnv + 1.0e-7f);
    float desired = 1.0f;
    if (rms > 0.004f) {
        // Waves MaxxVolume bidirectional leveling: gentle upward lift for quiet micro-details
        // + smooth downward compression for loud peaks (noise-gated below -48 dBFS)
        float raw = kClamp(targetRms / rms, minGain, maxGain);
        if (rms < 0.03f) {
            const float softLift = (rms - 0.004f) / 0.026f; // Smooth fade-in above noise floor
            raw = 1.0f + softLift * (raw - 1.0f);
        }
        desired = 1.0f + amount * (raw - 1.0f);
    }
    bs.gain += slew * (desired - bs.gain);
    return bs.gain;
}

void DspProcessor::processOutput(bool isExternal,
                                 float *interleavedSamples,
                                 uint32_t numFrames,
                                 uint32_t numChannels,
                                 uint32_t sampleRate) {
    if (!interleavedSamples || numFrames == 0 || numChannels < 1 || numChannels > 2) return;

    EndpointRuntimeState &st = isExternal ? mHpState : mSpkState;
    const uint32_t slot = __atomic_load_n(isExternal ? &mHpActive : &mSpkActive, __ATOMIC_ACQUIRE);
    const CompiledEndpointBank &bank = isExternal ? mHpBanks[slot] : mSpkBanks[slot];

    if (sampleRate >= 8000u && bank.sampleRate != sampleRate) {
        resetEndpoint(isExternal, sampleRate);
    }

    if (isExternal) {
        __atomic_add_fetch(&mHeadphoneFrames, numFrames, __ATOMIC_RELAXED);
    } else {
        __atomic_add_fetch(&mSpeakerFrames, numFrames, __ATOMIC_RELAXED);
    }

    if (!bank.enabled) return;

    const bool stereo = (numChannels == 2);

    float blockPeak = 0.0f;
    const uint32_t totalSamples = numFrames * numChannels;
    for (uint32_t k = 0; k < totalSamples; k += 4u) {
        const float a = kAbs(interleavedSamples[k]);
        if (a > blockPeak) blockPeak = a;
    }
    if (blockPeak < 1.0e-6f) {
        if (st.silentBlocks >= 8u) return;
        ++st.silentBlocks;
    } else {
        st.silentBlocks = 0u;
    }

    if (st.lastGen != bank.generation) {
        st.lastGen    = bank.generation;
        st.xfadeTotal = bank.xfadeFrames ? bank.xfadeFrames : 720u;
        st.xfadeRem   = st.xfadeTotal;
    }

    const uint32_t laLen = bank.lookaheadFrames;
    const float paramSlew = 0.004f;

    for (uint32_t i = 0; i < numFrames; ++i) {
        const float rawL = interleavedSamples[stereo ? (i * 2u) : i];
        const float rawR = stereo ? interleavedSamples[i * 2u + 1u] : rawL;

        st.curPreamp   += paramSlew * (bank.preampGain    - st.curPreamp);
        st.curBassMix  += paramSlew * (bank.bassMix       - st.curBassMix);
        st.curSideGain += paramSlew * (bank.sideGain      - st.curSideGain);
        st.curXtcAmt   += paramSlew * (bank.xtcAmount     - st.curXtcAmt);
        st.curAmbMix   += paramSlew * (bank.ambienceMix   - st.curAmbMix);
        st.curLeveler  += paramSlew * (bank.levelerAmount - st.curLeveler);
        st.curCrystal  += paramSlew * (bank.crystalAmount - st.curCrystal);
        st.curTube     += paramSlew * (bank.tubeAmount    - st.curTube);

        float l = rawL * st.curPreamp;
        float r = rawR * st.curPreamp;

        // ITU-R BS.1770 K-Weighted perceptual loudness sidechain (LUFS-aligned)
        float kwL = st.kWeightRlb[0].process(st.kWeightShelf[0].process(l, bank.kWeightShelf), bank.kWeightRlb);
        float kwR = stereo ? st.kWeightRlb[1].process(st.kWeightShelf[1].process(r, bank.kWeightShelf), bank.kWeightRlb) : kwL;
        const float pWide = 0.5f * (kwL * kwL + kwR * kwR);
        st.wideRmsEnv += bank.midRel * (pWide - st.wideRmsEnv);
        const float wideRms = kSqrt(st.wideRmsEnv + 1.0e-7f);

        // Stage 1: Apple-style Dynamic Sliding HPF Excursion Limiter (TPT SVF) / Static HPF
        if (bank.slidingHpfEnabled) {
            const float monoSub = 0.5f * (l + r);
            st.exSubLp += bank.exSubLpCoef * (monoSub - st.exSubLp);
            const float subMag = kAbs(st.exSubLp);
            const float exC = (subMag > st.exEnv) ? bank.exAtkCoef : bank.exRelCoef;
            st.exEnv += exC * (subMag - st.exEnv);
            // Begin sliding HPF upward above -13 dBFS sub-bass energy (0.22 -> 0.65)
            const float targetSlide = kClamp((st.exEnv - 0.22f) / 0.43f, 0.0f, 1.0f);
            const float slC = (targetSlide > st.exSlide) ? bank.exAtkCoef : bank.exRelCoef;
            st.exSlide += slC * (targetSlide - st.exSlide);
            const float svfG = bank.svfGMin + st.exSlide * (bank.svfGMax - bank.svfGMin);
            constexpr float kButterworthK = 1.41421356f;
            l = st.svfHpf[0].processHp(l, svfG, kButterworthK);
            if (stereo) r = st.svfHpf[1].processHp(r, svfG, kButterworthK);
        } else if (bank.hpf.active) {
            l = st.hpf[0].process(l, bank.hpf);
            if (stereo) r = st.hpf[1].process(r, bank.hpf);
        }

        // Stage 2: DTS TruBass Missing-Fundamental 2nd+3rd Harmonic Bass
        if (st.curBassMix > 0.001f) {
            const float loudnessScale = kClamp(1.18f - wideRms * 1.35f, 0.45f, 1.18f);
            const float mono   = 0.5f * (l + r);
            const float sub    = st.bassLp.process(mono, bank.bassExtract);
            const float harm2  = kAbs(sub) * 1.65f;
            const float harm3  = (kSoftTanh(sub * 2.6f) - sub * 0.55f);
            const float shaped = harm2 * 0.55f + harm3 * 0.45f;
            const float harm   = st.bassBp.process(shaped, bank.bassBandPass) * (st.curBassMix * loudnessScale);
            l += harm;
            r += harm;
        }

        // Stage 3: 10-Band Hybrid EQ + Dialogue + DTS Definition + FOCUS Elevation
        for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
            if (bank.eq[b].active) {
                l = st.eq[b][0].process(l, bank.eq[b]);
                if (stereo) r = st.eq[b][1].process(r, bank.eq[b]);
            }
        }
        // Waves MaxxDialog: isolate Center (Mid) channel for vocal clarity without coloring Side music/SFX
        if (bank.dialogue.active) {
            if (stereo) {
                const float mid  = 0.5f * (l + r);
                const float side = 0.5f * (l - r);
                const float midBoost = st.dialogueMid.process(mid, bank.dialogue) * (1.0f + bank.centerDlgGain);
                l = midBoost + side;
                r = midBoost - side;
            } else {
                l = st.dialogueMid.process(l, bank.dialogue) * (1.0f + bank.centerDlgGain);
            }
        }
        // ViPER AnalogX / 6N1J Tube Warmth: gentle asymmetric 2nd-harmonic saturation + DC blocker
        if (st.curTube > 0.002f) {
            auto applyTube = [&](float x, int ch) -> float {
                const float nl = x + st.curTube * (x * x);
                const float y  = nl - st.tubeDcIn[ch] + 0.995f * st.tubeDcOut[ch];
                st.tubeDcIn[ch]  = nl;
                st.tubeDcOut[ch] = y;
                return y;
            };
            l = applyTube(l, 0);
            if (stereo) r = applyTube(r, 1);
        }
        if ((bank.sheenMix > 0.001f || bank.defAmount > 0.01f) && bank.sheenHp.active) {
            const float hL = st.sheenHp[0].process(l, bank.sheenHp);
            const float aL = kAbs(hL);
            st.defFastEnv[0] += bank.defFastAtk * (aL - st.defFastEnv[0]);
            st.defSlowEnv[0] += bank.defSlowAtk * (aL - st.defSlowEnv[0]);
            const float trL = kClamp((st.defFastEnv[0] - st.defSlowEnv[0]) * 4.0f, 0.0f, 0.65f);
            l += hL * (trL * bank.defAmount) + kSoftTanh(hL * 1.8f) * bank.sheenMix;
            if (stereo) {
                const float hR = st.sheenHp[1].process(r, bank.sheenHp);
                const float aR = kAbs(hR);
                st.defFastEnv[1] += bank.defFastAtk * (aR - st.defFastEnv[1]);
                st.defSlowEnv[1] += bank.defSlowAtk * (aR - st.defSlowEnv[1]);
                const float trR = kClamp((st.defFastEnv[1] - st.defSlowEnv[1]) * 4.0f, 0.0f, 0.65f);
                r += hR * (trR * bank.defAmount) + kSoftTanh(hR * 1.8f) * bank.sheenMix;
            }
        }
        if (bank.focusNotch.active) {
            l = st.focusNotch[0].process(l, bank.focusNotch);
            if (stereo) r = st.focusNotch[1].process(r, bank.focusNotch);
        }
        if (bank.focusLift.active) {
            l = st.focusLift[0].process(l, bank.focusLift);
            if (stereo) r = st.focusLift[1].process(r, bank.focusLift);
        }

        // Audyssey Dynamic EQ (Fletcher-Munson Equal-Loudness Compensation):
        // At low listening levels (wideRms < 0.08), smoothly blends in +3.8 dB sub-warmth
        // and +2.2 dB treble air so quiet playback stays rich; fades to 0 at loud levels!
        if (st.curLeveler > 0.05f && bank.dynEqLow.active && bank.dynEqHigh.active) {
            const float lowVolWeight = kClamp((0.10f - wideRms) / 0.08f, 0.0f, 1.0f) * st.curLeveler;
            const float dL = st.dynEqHigh[0].process(st.dynEqLow[0].process(l, bank.dynEqLow), bank.dynEqHigh);
            l += (dL - l) * lowVolWeight;
            if (stereo) {
                const float dR = st.dynEqHigh[1].process(st.dynEqLow[1].process(r, bank.dynEqLow), bank.dynEqHigh);
                r += (dR - r) * lowVolWeight;
            }
        }

        // Phase-Coherent 3-Band LR4 Split
        float lowL   = st.xLowLp[0].process(l, bank.xoverLowLp);
        float hi250L = st.xLowHp[0].process(l, bank.xoverLowHp);
        float midL   = st.xHighLp[0].process(hi250L, bank.xoverHighLp);
        float highL  = st.xHighHp[0].process(hi250L, bank.xoverHighHp);

        float lowR = lowL, midR = midL, highR = highL;
        if (stereo) {
            lowR  = st.xLowLp[1].process(r, bank.xoverLowLp);
            float hi250R = st.xLowHp[1].process(r, bank.xoverLowHp);
            midR  = st.xHighLp[1].process(hi250R, bank.xoverHighLp);
            highR = st.xHighHp[1].process(hi250R, bank.xoverHighHp);
        }

        // Creative SBX Crystalizer: full-band dual-envelope transient punch on Low & Mid/High
        if (st.curCrystal > 0.01f) {
            const float lowMag = 0.5f * (kAbs(lowL) + kAbs(lowR));
            st.crystLowFast += bank.crystFastAtk * (lowMag - st.crystLowFast);
            st.crystLowSlow += bank.crystSlowAtk * (lowMag - st.crystLowSlow);
            const float lowPunch = 1.0f + st.curCrystal * kClamp((st.crystLowFast - st.crystLowSlow) * 3.2f, 0.0f, 0.45f);
            lowL *= lowPunch;
            lowR *= lowPunch;

            const float midMag = 0.5f * (kAbs(midL) + kAbs(midR) + kAbs(highL) + kAbs(highR));
            st.crystMidFast += bank.crystFastAtk * (midMag - st.crystMidFast);
            st.crystMidSlow += bank.crystSlowAtk * (midMag - st.crystMidSlow);
            const float midPunch = 1.0f + st.curCrystal * kClamp((st.crystMidFast - st.crystMidSlow) * 3.6f, 0.0f, 0.50f);
            midL  *= midPunch; midR  *= midPunch;
            highL *= midPunch; highR *= midPunch;
        }

        // Stage 4: Spatial Virtualizer (Bass-Mono + TruSurround HRTF + XTC / Binaural + 4-Tap 3D Room)
        if (stereo) {
            const float lowMono = 0.5f * (lowL + lowR);
            lowL = 0.78f * lowMono + 0.22f * lowL;
            lowR = 0.78f * lowMono + 0.22f * lowR;

            if (kAbs(st.curSideGain - 1.0f) > 0.005f || bank.allPassCoef1 > 0.01f) {
                const float mMid = 0.5f * (midL + midR);
                float       sMid = 0.5f * (midL - midR);
                if (bank.allPassCoef1 > 0.01f) sMid = st.sideAllPass1.process(sMid, bank.allPassCoef1);
                if (bank.allPassCoef2 > 0.01f) sMid = st.sideAllPass2.process(sMid, bank.allPassCoef2);
                if (bank.sideHrtfDip.active)   sMid = st.sideHrtfDip.process(sMid, bank.sideHrtfDip);
                if (bank.sideHrtfPeak.active)  sMid = st.sideHrtfPeak.process(sMid, bank.sideHrtfPeak);
                if (st.curLeveler > 0.005f) {
                    const float gSide = updateBandDrc(st.drcSide, sMid * sMid,
                                                      bank.midAtk, bank.midRel, bank.drcSlew,
                                                      0.09f, 0.55f, 1.35f, st.curLeveler);
                    sMid *= gSide;
                }
                sMid *= st.curSideGain;
                midL = mMid + sMid;
                midR = mMid - sMid;

                const float mHi = 0.5f * (highL + highR);
                const float sHi = 0.5f * (highL - highR) * (1.0f + (st.curSideGain - 1.0f) * 0.75f);
                highL = mHi + sHi;
                highR = mHi - sHi;
            }

            // Speaker Acoustic XTC OR Headphone Binaural Crossfeed
            if (st.curXtcAmt > 0.005f || bank.binauralMix > 0.005f) {
                const uint32_t xRd = (st.xtcWriteIdx + kMaxXtcFrames - bank.xtcDelayFrames) & (kMaxXtcFrames - 1u);
                const float dL = st.xtcBufL[xRd];
                const float dR = st.xtcBufR[xRd];
                st.xtcBufL[st.xtcWriteIdx] = midL;
                st.xtcBufR[st.xtcWriteIdx] = midR;
                st.xtcWriteIdx = (st.xtcWriteIdx + 1u) & (kMaxXtcFrames - 1u);

                if (st.curXtcAmt > 0.005f) {
                    const float norm = 1.0f / (1.0f + st.curXtcAmt * 0.35f);
                    midL = (midL - st.curXtcAmt * dR) * norm;
                    midR = (midR - st.curXtcAmt * dL) * norm;
                } else if (bank.binauralMix > 0.005f && bank.binauralLp.active) {
                    const float cfL = st.binauralLp[0].process(dR, bank.binauralLp);
                    const float cfR = st.binauralLp[1].process(dL, bank.binauralLp);
                    const float norm = 1.0f / (1.0f + bank.binauralMix * 0.5f);
                    midL = (midL + bank.binauralMix * cfL) * norm;
                    midR = (midR + bank.binauralMix * cfR) * norm;
                }
            }

            // Jot / Gerzon 4x4 Orthogonal Hadamard Feedback Delay Network (FDN)
            if (st.curAmbMix > 0.001f) {
                float d[4];
                for (int k = 0; k < 4; ++k) {
                    const uint32_t idx = st.fdnIdx[k];
                    const float rawTap = st.fdnBuf[k][idx];
                    st.fdnLp[k] += bank.fdnDamp * (rawTap - st.fdnLp[k]);
                    d[k] = st.fdnLp[k];
                }
                // Normalized 4x4 Hadamard unitary scattering: H4 * d * 0.5
                const float h0 = 0.5f * (d[0] + d[1] + d[2] + d[3]);
                const float h1 = 0.5f * (d[0] - d[1] + d[2] - d[3]);
                const float h2 = 0.5f * (d[0] + d[1] - d[2] - d[3]);
                const float h3 = 0.5f * (d[0] - d[1] - d[2] + d[3]);

                const float inL = midL * 0.5f;
                const float inR = midR * 0.5f;
                const float nxt[4] = {
                    inL + bank.fdnFbGain * h0,
                    inR + bank.fdnFbGain * h1,
                   -inL + bank.fdnFbGain * h2,
                   -inR + bank.fdnFbGain * h3,
                };
                for (int k = 0; k < 4; ++k) {
                    const uint32_t idx = st.fdnIdx[k];
                    st.fdnBuf[k][idx] = nxt[k];
                    uint32_t nextIdx = idx + 1u;
                    if (nextIdx >= bank.fdnDelay[k]) nextIdx = 0u;
                    st.fdnIdx[k] = nextIdx;
                }

                const float fdnL = (d[0] + d[2] - d[1]) * 0.45f;
                const float fdnR = (d[1] + d[3] - d[0]) * 0.45f;
                midL += fdnL * st.curAmbMix;
                midR += fdnR * st.curAmbMix;
            }
        }

        // Stage 5: 3-Band LR4 Multiband DRC (tighter ceiling in Night Mode)
        if (st.curLeveler > 0.005f) {
            const float lowTarget = bank.isNightMode ? 0.09f : 0.13f;
            const float midTarget = bank.isNightMode ? 0.12f : 0.14f;
            const float lowMin    = bank.isNightMode ? 0.32f : 0.50f;
            const float gLow = updateBandDrc(st.drcLow, 0.5f * (lowL * lowL + lowR * lowR),
                                             bank.lowAtk, bank.lowRel, bank.drcSlew,
                                             lowTarget, lowMin, 1.38f, st.curLeveler);
            const float gMid = updateBandDrc(st.drcMid, 0.5f * (midL * midL + midR * midR),
                                             bank.midAtk, bank.midRel, bank.drcSlew,
                                             midTarget, 0.55f, 1.48f, st.curLeveler);
            const float gHi  = updateBandDrc(st.drcHigh, 0.5f * (highL * highL + highR * highR),
                                             bank.hiAtk, bank.hiRel, bank.drcSlew,
                                             0.08f, 0.55f, 1.25f, st.curLeveler);
            lowL  *= gLow; lowR  *= gLow;
            midL  *= gMid; midR  *= gMid;
            highL *= gHi;  highR *= gHi;
        }

        // BBE Sonic Maximizer 3-Band Group-Delay Alignment (restores transient time-coherence)
        if (bank.bbeEnabled) {
            const uint32_t mRd = (st.bbeWriteIdx + kMaxBbeFrames - bank.bbeMidDelay)  & (kMaxBbeFrames - 1u);
            const uint32_t hRd = (st.bbeWriteIdx + kMaxBbeFrames - bank.bbeHighDelay) & (kMaxBbeFrames - 1u);
            st.bbeMidBufL[st.bbeWriteIdx]  = midL;
            st.bbeMidBufR[st.bbeWriteIdx]  = midR;
            st.bbeHighBufL[st.bbeWriteIdx] = highL;
            st.bbeHighBufR[st.bbeWriteIdx] = highR;
            midL  = st.bbeMidBufL[mRd];
            midR  = st.bbeMidBufR[mRd];
            highL = st.bbeHighBufL[hRd];
            highR = st.bbeHighBufR[hRd];
            st.bbeWriteIdx = (st.bbeWriteIdx + 1u) & (kMaxBbeFrames - 1u);
        }

        const float preLimL = lowL + midL + highL;
        const float preLimR = stereo ? (lowR + midR + highR) : preLimL;

        // Stage 6: 2 ms Lookahead Limiter + Per-Channel Safety + C1 Ceiling
        const float lookaheadPeak = kAbs(preLimL) > kAbs(preLimR) ? kAbs(preLimL) : kAbs(preLimR);
        const float limThresh = bank.isNightMode ? 0.72f : 0.89f;
        const float targetPkGain = (lookaheadPeak > limThresh) ? (limThresh / lookaheadPeak) : 1.0f;
        const float pkCoef = (targetPkGain < st.peakGain) ? bank.limAttack : bank.limRelease;
        st.peakGain += pkCoef * (targetPkGain - st.peakGain);

        const uint32_t readIdx = (st.laWriteIdx + kMaxLookaheadFrames - laLen) % kMaxLookaheadFrames;
        const float delayedL = st.laBufL[readIdx];
        const float delayedR = st.laBufR[readIdx];
        float outL = delayedL * st.peakGain;
        float outR = delayedR * st.peakGain;
        st.laBufL[st.laWriteIdx] = preLimL;
        st.laBufR[st.laWriteIdx] = preLimR;
        st.laWriteIdx = (st.laWriteIdx + 1u) % kMaxLookaheadFrames;

        auto perChLimit = [&](float x, float &g) -> float {
            const float ax = kAbs(x);
            const float tgt = (ax > 0.92f) ? (0.92f / ax) : 1.0f;
            const float coef = (tgt < g) ? bank.limAttack : bank.limRelease;
            g += coef * (tgt - g);
            return x * g;
        };
        outL = perChLimit(outL, st.chLimGain[0]);
        if (stereo) outR = perChLimit(outR, st.chLimGain[1]);

        // Apple speakersafetyd-inspired Voice-Coil Thermal Protector (only trims sustained >4s overload)
        if (bank.thermalEnabled) {
            const float instPow = stereo ? (0.5f * (outL * outL + outR * outR)) : (outL * outL);
            st.thermalPow += bank.thermalCoef * (instPow - st.thermalPow);
            float tgtTherm = 1.0f;
            if (st.thermalPow > 0.16f) {
                tgtTherm = kClamp(kSqrt(0.16f / st.thermalPow), 0.75f, 1.0f); // max -2.5 dB gentle thermal trim
            }
            st.thermalGain += (bank.thermalCoef * 4.0f) * (tgtTherm - st.thermalGain);
            outL *= st.thermalGain;
            if (stereo) outR *= st.thermalGain;
        }

        auto softCeiling = [](float x) -> float {
            constexpr float kKnee = 0.94f;
            constexpr float kSpan = 0.055f;
            if (x > kKnee)  return  kKnee + kSpan * kSoftTanh((x - kKnee) / kSpan);
            if (x < -kKnee) return -kKnee - kSpan * kSoftTanh((-x - kKnee) / kSpan);
            return x;
        };
        outL = softCeiling(outL);
        if (stereo) outR = softCeiling(outR);

        if (st.xfadeRem > 0u) {
            const float alpha = 1.0f - (static_cast<float>(st.xfadeRem) / static_cast<float>(st.xfadeTotal));
            const float refL = softCeiling(delayedL * st.peakGain);
            const float refR = softCeiling(delayedR * st.peakGain);
            outL = refL * (1.0f - alpha) + outL * alpha;
            if (stereo) outR = refR * (1.0f - alpha) + outR * alpha;
            --st.xfadeRem;
        }

        interleavedSamples[stereo ? (i * 2u) : i] = outL;
        if (stereo) interleavedSamples[i * 2u + 1u] = outR;
    }
}

void DspProcessor::processInput(bool isExternal,
                                float *interleavedSamples,
                                uint32_t numFrames,
                                uint32_t numChannels,
                                uint32_t sampleRate) {
    if (!interleavedSamples || numFrames == 0 || numChannels < 1 || numChannels > 2) return;

    const uint32_t slot = __atomic_load_n(isExternal ? &mExtMicActive : &mIntMicActive, __ATOMIC_ACQUIRE);
    const CompiledMicBank &bank = isExternal ? mExtMicBanks[slot] : mIntMicBanks[slot];
    if (sampleRate >= 8000u && bank.sampleRate != sampleRate) {
        resetMic(sampleRate, isExternal);
    }
    __atomic_add_fetch(&mMicFrames, numFrames, __ATOMIC_RELAXED);
    if (!bank.enabled) return;

    const bool stereo = (numChannels == 2);
    MicRuntimeState &st = isExternal ? mExtMicState : mIntMicState;

    for (uint32_t i = 0; i < numFrames; ++i) {
        float l = interleavedSamples[stereo ? (i * 2u) : i];
        float r = stereo ? interleavedSamples[i * 2u + 1u] : l;

        // Stage M1: Voice Clarity EQ (115 Hz fan/rumble cut + 2.6 kHz presence + 7.2 kHz soft de-ess)
        if (bank.micHpf.active) {
            l = st.hpf[0].process(l, bank.micHpf);
            if (stereo) r = st.hpf[1].process(r, bank.micHpf);
        }
        if (bank.vocalBell.active) {
            l = st.vocal[0].process(l, bank.vocalBell);
            if (stereo) r = st.vocal[1].process(r, bank.vocalBell);
        }
        if (bank.deEss.active) {
            l = st.deEss[0].process(l, bank.deEss);
            if (stereo) r = st.deEss[1].process(r, bank.deEss);
        }

        // Stage M2: Nahimic-style Smooth Adaptive Noise Gate with 200 ms hold + hysteresis
        if (bank.gateOpenThr > 0.0f) {
            const float mag = stereo ? (kAbs(l) > kAbs(r) ? kAbs(l) : kAbs(r)) : kAbs(l);
            const float ec = (mag > st.env) ? bank.gateAtk : bank.gateRel;
            st.env += ec * (mag - st.env);

            float targetG = bank.gateFloorGain;
            if (st.env >= bank.gateOpenThr) {
                st.holdRem = bank.gateHoldFrames;
                targetG = 1.0f;
            } else if (st.holdRem > 0u) {
                --st.holdRem;
                targetG = 1.0f;
            } else if (st.env >= bank.gateCloseThr) {
                const float t = (st.env - bank.gateCloseThr) / (bank.gateOpenThr - bank.gateCloseThr + 1.0e-6f);
                targetG = bank.gateFloorGain + t * (1.0f - bank.gateFloorGain);
            }
            const float gCoef = (targetG > st.gateGain) ? bank.gateAtk : bank.gateRel;
            st.gateGain += gCoef * (targetG - st.gateGain);
            l *= st.gateGain;
            if (stereo) r *= st.gateGain;
        }

        // Stage M3: Gentle Speech Stabilizer + Soft Ceiling
        if (bank.clarityAmount > 0.01f && st.gateGain > 0.5f) {
            const float gSp = updateBandDrc(st.speechDrc, 0.5f * (l * l + r * r),
                                            0.002f, 0.0001f, 0.0004f,
                                            0.18f, 0.65f, 1.50f, bank.clarityAmount * 0.6f);
            l *= gSp;
            if (stereo) r *= gSp;
        }

        if (kAbs(l) > 0.94f) l = (l > 0.0f ? 1.0f : -1.0f) * (0.94f + 0.055f * kSoftTanh((kAbs(l) - 0.94f) / 0.055f));
        if (stereo && kAbs(r) > 0.94f) r = (r > 0.0f ? 1.0f : -1.0f) * (0.94f + 0.055f * kSoftTanh((kAbs(r) - 0.94f) / 0.055f));

        interleavedSamples[stereo ? (i * 2u) : i] = l;
        if (stereo) interleavedSamples[i * 2u + 1u] = r;
    }
}

} // namespace OpenDolby
