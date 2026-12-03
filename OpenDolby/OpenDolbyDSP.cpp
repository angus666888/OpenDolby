//
//  OpenDolbyDSP.cpp
//  OpenDolby (v5 Pro Engine — Dolby DAX3 + Boom 3D Architecture Synthesis)
//

#include "OpenDolbyDSP.hpp"

namespace OpenDolby {

static constexpr float kEqFreqs[kOpenDolbyEqBands] = {
    31.0f, 62.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f
};

void EndpointRuntimeState::reset() {
    for (int c = 0; c < 2; ++c) {
        hpf[c].reset();
        dialogue[c].reset();
        sheenHp[c].reset();
        xLowLp[c].reset();
        xLowHp[c].reset();
        xHighLp[c].reset();
        xHighHp[c].reset();
        chLimGain[c] = 1.0f;
        for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
            eq[b][c].reset();
        }
    }
    bassLp.reset();
    bassBp.reset();
    sideAllPass1.reset();
    sideAllPass2.reset();
    drcLow.reset();
    drcMid.reset();
    drcHigh.reset();
    drcSide.reset();
    wideRmsEnv   = 0.02f;
    peakGain     = 1.0f;
    xfadeRem     = 0;
    silentBlocks = 0;
    laWriteIdx   = 0;
    ambWriteIdx  = 0;
    for (uint32_t i = 0; i < kMaxLookaheadFrames; ++i) {
        laBufL[i] = 0.0f;
        laBufR[i] = 0.0f;
    }
    xtcWriteIdx = 0;
    for (uint32_t i = 0; i < kMaxXtcFrames; ++i) {
        xtcBufL[i] = 0.0f;
        xtcBufR[i] = 0.0f;
    }
    ambDampL = 0.0f;
    ambDampR = 0.0f;
    for (uint32_t i = 0; i < kMaxAmbienceFrames; ++i) {
        ambBufL[i] = 0.0f;
        ambBufR[i] = 0.0f;
    }
}

DspProcessor::DspProcessor() {
    fillDefaultConfig(mConfig, kOpenDolbyPresetDynamic);
    recompileLocked(48000, 48000);
}

void DspProcessor::fillPresetEndpoint(OpenDolbyEndpointConfig &ep, OpenDolbyPresetId preset, bool isHeadphone) {
    for (uint32_t i = 0; i < kOpenDolbyEqBands; ++i) ep.eqTenthsDb[i] = 0;
    ep.presetId       = static_cast<uint8_t>(preset);
    ep.hpfHz          = isHeadphone ? 0u : 80u;
    ep.preampTenthsDb = 0;
    ep.reserved       = 0;

    switch (preset) {
        case kOpenDolbyPresetFlat:
            ep.enabled         = isHeadphone ? 0u : 1u;
            ep.hpfHz           = 0u;
            ep.bassEnhance     = 0u;
            ep.stereoWidth     = 50u;
            ep.dialogueEnhance = 0u;
            ep.volumeLeveler   = 0u;
            break;

        case kOpenDolbyPresetDynamic: {
            static constexpr int16_t kSpk[10] = { 0, 20, 45, 20, -10, -15, 15, 30, 35, 25 };
            static constexpr int16_t kHp[10]  = { 15, 20, 15, 0, 0, 0, 10, 15, 20, 15 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled         = 1u;
            ep.bassEnhance     = isHeadphone ? 20u : 45u;
            ep.stereoWidth     = isHeadphone ? 58u : 70u;
            ep.dialogueEnhance = isHeadphone ? 15u : 30u;
            ep.volumeLeveler   = isHeadphone ? 25u : 55u;
            break;
        }

        case kOpenDolbyPresetGaming: {
            static constexpr int16_t kSpk[10] = { 0, 25, 50, 15, -15, -5, 35, 45, 40, 25 };
            static constexpr int16_t kHp[10]  = { 20, 25, 15, -5, -5, 5, 25, 35, 30, 15 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled         = 1u;
            ep.bassEnhance     = isHeadphone ? 25u : 50u;
            ep.stereoWidth     = isHeadphone ? 68u : 80u;
            ep.dialogueEnhance = isHeadphone ? 30u : 45u;
            ep.volumeLeveler   = isHeadphone ? 35u : 60u;
            break;
        }

        case kOpenDolbyPresetMovie: {
            static constexpr int16_t kSpk[10] = { 0, 30, 55, 25, -5, 10, 35, 30, 25, 20 };
            static constexpr int16_t kHp[10]  = { 25, 30, 20, 5, 0, 10, 25, 20, 15, 10 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled         = 1u;
            ep.bassEnhance     = isHeadphone ? 30u : 55u;
            ep.stereoWidth     = isHeadphone ? 65u : 76u;
            ep.dialogueEnhance = isHeadphone ? 35u : 50u;
            ep.volumeLeveler   = isHeadphone ? 40u : 65u;
            break;
        }

        case kOpenDolbyPresetMusic: {
            static constexpr int16_t kSpk[10] = { 0, 15, 35, 15, -5, -10, 10, 20, 30, 25 };
            static constexpr int16_t kHp[10]  = { 10, 15, 10, 0, 0, 0, 5, 10, 15, 10 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = isHeadphone ? kHp[i] : kSpk[i];
            ep.enabled         = 1u;
            ep.bassEnhance     = isHeadphone ? 10u : 35u;
            ep.stereoWidth     = isHeadphone ? 54u : 64u;
            ep.dialogueEnhance = 10u;
            ep.volumeLeveler   = isHeadphone ? 15u : 40u;
            break;
        }

        case kOpenDolbyPresetVoice: {
            static constexpr int16_t kSpk[10] = { -40, -30, -10, 0, 15, 30, 45, 35, 10, 0 };
            for (uint32_t i = 0; i < 10; ++i) ep.eqTenthsDb[i] = kSpk[i];
            ep.enabled         = 1u;
            ep.hpfHz           = isHeadphone ? 60u : 100u;
            ep.bassEnhance     = 0u;
            ep.stereoWidth     = 50u;
            ep.dialogueEnhance = 65u;
            ep.volumeLeveler   = 55u;
            break;
        }

        case kOpenDolbyPresetCustom:
        default:
            ep.enabled         = isHeadphone ? 0u : 1u;
            ep.bassEnhance     = 0u;
            ep.stereoWidth     = 50u;
            ep.dialogueEnhance = 0u;
            ep.volumeLeveler   = 0u;
            break;
    }
}

void DspProcessor::fillDefaultConfig(OpenDolbyConfig &cfg, OpenDolbyPresetId spkPreset) {
    cfg.magic   = kOpenDolbyConfigMagic;
    cfg.version = kOpenDolbyConfigVersion;
    fillPresetEndpoint(cfg.speaker, spkPreset, false);
    fillPresetEndpoint(cfg.headphone, kOpenDolbyPresetMusic, true);
    cfg.headphone.enabled = 0u;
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

void DspProcessor::compileEndpoint(const OpenDolbyEndpointConfig &cfg, uint32_t sr, uint32_t gen, CompiledEndpointBank &out) {
    const uint32_t safeSr = (sr >= 8000u) ? sr : 48000u;
    const float fs = static_cast<float>(safeSr);
    out = CompiledEndpointBank{};
    out.generation = gen;
    out.enabled    = (cfg.enabled != 0);
    out.sampleRate = safeSr;
    if (!out.enabled) return;

    uint32_t la = safeSr / 500u; // 2.0 ms lookahead
    if (la < 16u) la = 16u;
    if (la >= kMaxLookaheadFrames) la = kMaxLookaheadFrames - 1u;
    out.lookaheadFrames = la;

    uint32_t xf = (safeSr * 15u) / 1000u; // 15 ms crossfade
    if (xf < 64u) xf = 64u;
    out.xfadeFrames = xf;

    // Acoustic Crosstalk Cancellation (XTC) ITD delay: ~0.21 ms (10 samples @ 48 kHz)
    uint32_t xtcD = safeSr / 4800u;
    if (xtcD < 4u) xtcD = 4u;
    if (xtcD >= kMaxXtcFrames) xtcD = kMaxXtcFrames - 1u;
    out.xtcDelayFrames = xtcD;

    // 4-tap asymmetrical stereo early-reflection diffuser (Boom 3D 3D Surround Room)
    auto clampTap = [](uint32_t ms, uint32_t rate) -> uint32_t {
        uint32_t t = (rate * ms) / 1000u;
        if (t < 16u) t = 16u;
        if (t >= kMaxAmbienceFrames) t = kMaxAmbienceFrames - 1u;
        return t;
    };
    out.ambTapL1 = clampTap(11u, safeSr);
    out.ambTapR1 = clampTap(15u, safeSr);
    out.ambTapL2 = clampTap(23u, safeSr);
    out.ambTapR2 = clampTap(31u, safeSr);

    if (cfg.hpfHz >= 20u && cfg.hpfHz <= 300u) {
        out.hpf = makeHighPass(static_cast<float>(cfg.hpfHz), 0.70710678f, fs);
    }

    const float bassAmt = kClamp(static_cast<float>(cfg.bassEnhance) * 0.01f, 0.0f, 1.0f);
    out.bassMix = bassAmt * 0.36f;
    if (out.bassMix > 0.001f) {
        out.bassExtract  = makeLowPass(120.0f, 0.70710678f, fs);
        out.bassBandPass = makeBandPass(165.0f, 0.85f, fs);
    }

    // Hybrid Shelf + Peaking EQ (Boom 3D lowShelf + nBand + highShelf topology):
    // Band 0 (31 Hz) -> Low-Shelf @ 55 Hz, Band 9 (16 kHz) -> High-Shelf @ 11 kHz,
    // Bands 1..8 -> Peaking EQ bells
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

    const float dlgDb = kClamp(static_cast<float>(cfg.dialogueEnhance) * 0.045f, 0.0f, 4.5f);
    out.dialogue = makePeakingEq(2800.0f, 0.9f, dlgDb, fs);

    const float fidelityDrive = kClamp((static_cast<float>(cfg.dialogueEnhance) * 0.5f +
                                        static_cast<float>(cfg.bassEnhance) * 0.3f) * 0.01f, 0.0f, 1.0f);
    out.sheenMix = fidelityDrive * 0.05f;
    if (out.sheenMix > 0.001f) {
        out.sheenHp = makeHighPass(5200.0f, 0.70710678f, fs);
    }

    // 3-Band LR4 Crossover (250 Hz & 3500 Hz)
    out.xoverLowLp  = makeLowPass(250.0f, 0.70710678f, fs);
    out.xoverLowHp  = makeHighPass(250.0f, 0.70710678f, fs);
    out.xoverHighLp = makeLowPass(3500.0f, 0.70710678f, fs);
    out.xoverHighHp = makeHighPass(3500.0f, 0.70710678f, fs);

    // Dynamic Gain Reduction / Auto-Headroom (equalizerGlobalGain + preampGainFactor)
    float maxBoostDb = 0.0f;
    for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
        const float dB = static_cast<float>(cfg.eqTenthsDb[b]) * 0.1f;
        if (dB > maxBoostDb) maxBoostDb = dB;
    }
    maxBoostDb += dlgDb * 0.45f;
    const float autoHeadroomDb = -kClamp(maxBoostDb * 0.52f, 0.0f, 4.2f);
    const float preampDb = kClamp(static_cast<float>(cfg.preampTenthsDb) * 0.1f + autoHeadroomDb, -15.0f, 12.0f);
    out.preampGain = kDbToLinear(preampDb);

    // True 3D Surround Virtualizer (Boom 3D + Dolby Virtual Speaker style):
    // stereoWidth 0..50 -> mono..neutral; 50..100 -> strong M/S + XTC + 3D room diffuser
    const float wNorm = (cfg.stereoWidth > 50u) ? (static_cast<float>(cfg.stereoWidth - 50u) / 50.0f) : 0.0f;
    out.sideGain     = (cfg.stereoWidth <= 50u)
                         ? (static_cast<float>(cfg.stereoWidth) * 0.02f)
                         : (1.0f + wNorm * 1.45f); // up to 2.45x surround width
    out.xtcAmount    = wNorm * 0.40f;              // up to 0.40 feedforward crosstalk cancellation
    out.allPassCoef1 = (wNorm > 0.05f) ? (0.35f + wNorm * 0.20f) : 0.0f;
    out.allPassCoef2 = (wNorm > 0.20f) ? (0.24f + wNorm * 0.16f) : 0.0f;
    out.ambienceMix  = wNorm * 0.22f;              // audible, lush 3D room wrap-around (-13 dB max)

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

void DspProcessor::recompileLocked(uint32_t spkSr, uint32_t hpSr) {
    const uint32_t gen = ++mGenSeq;
    const uint32_t nextSpk = (__atomic_load_n(&mSpkActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileEndpoint(mConfig.speaker, spkSr, gen, mSpkBanks[nextSpk]);
    __atomic_store_n(&mSpkActive, nextSpk, __ATOMIC_RELEASE);

    const uint32_t nextHp = (__atomic_load_n(&mHpActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
    compileEndpoint(mConfig.headphone, hpSr, gen, mHpBanks[nextHp]);
    __atomic_store_n(&mHpActive, nextHp, __ATOMIC_RELEASE);
}

void DspProcessor::setConfig(const OpenDolbyConfig &cfg) {
    if (!validateConfig(cfg)) return;
    mConfig = cfg;
    const uint32_t spkSr = mSpkState.compiledSr ? mSpkState.compiledSr : 48000u;
    const uint32_t hpSr  = mHpState.compiledSr  ? mHpState.compiledSr  : 48000u;
    recompileLocked(spkSr, hpSr);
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
    const uint32_t spkSr = mSpkState.compiledSr ? mSpkState.compiledSr : 48000u;
    const uint32_t hpSr  = mHpState.compiledSr  ? mHpState.compiledSr  : 48000u;
    recompileLocked(spkSr, hpSr);
}

void DspProcessor::resetEndpoint(bool isExternal, uint32_t sampleRate) {
    const uint32_t sr = (sampleRate >= 8000u) ? sampleRate : 48000u;
    const uint32_t gen = ++mGenSeq;
    if (isExternal) {
        mHpState.reset();
        mHpState.compiledSr = sr;
        const uint32_t nextHp = (__atomic_load_n(&mHpActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
        compileEndpoint(mConfig.headphone, sr, gen, mHpBanks[nextHp]);
        mHpState.lastGen     = gen;
        mHpState.curPreamp   = mHpBanks[nextHp].preampGain;
        mHpState.curBassMix  = mHpBanks[nextHp].bassMix;
        mHpState.curSideGain = mHpBanks[nextHp].sideGain;
        mHpState.curXtcAmt   = mHpBanks[nextHp].xtcAmount;
        mHpState.curAmbMix   = mHpBanks[nextHp].ambienceMix;
        mHpState.curLeveler  = mHpBanks[nextHp].levelerAmount;
        __atomic_store_n(&mHpActive, nextHp, __ATOMIC_RELEASE);
    } else {
        mSpkState.reset();
        mSpkState.compiledSr = sr;
        const uint32_t nextSpk = (__atomic_load_n(&mSpkActive, __ATOMIC_RELAXED) ^ 1u) & 1u;
        compileEndpoint(mConfig.speaker, sr, gen, mSpkBanks[nextSpk]);
        mSpkState.lastGen     = gen;
        mSpkState.curPreamp   = mSpkBanks[nextSpk].preampGain;
        mSpkState.curBassMix  = mSpkBanks[nextSpk].bassMix;
        mSpkState.curSideGain = mSpkBanks[nextSpk].sideGain;
        mSpkState.curXtcAmt   = mSpkBanks[nextSpk].xtcAmount;
        mSpkState.curAmbMix   = mSpkBanks[nextSpk].ambienceMix;
        mSpkState.curLeveler  = mSpkBanks[nextSpk].levelerAmount;
        __atomic_store_n(&mSpkActive, nextSpk, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&mLastSampleRate, sr, __ATOMIC_RELAXED);
}

static inline float updateBandDrc(BandDrcState &bs, float p, float atk, float rel,
                                  float slew, float targetRms, float minGain, float maxGain,
                                  float amount) {
    const float ec = (p > bs.rmsEnv) ? atk : rel;
    bs.rmsEnv += ec * (p - bs.rmsEnv);
    const float rms = kSqrt(bs.rmsEnv + 1.0e-7f);
    float desired = 1.0f;
    if (rms > 0.004f) {
        const float raw = kClamp(targetRms / rms, minGain, maxGain);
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

    // Silence detection (Boom 3D CheckForSilence style): after 8 consecutive silent blocks
    // (~80 ms) filter & lookahead tails have decayed, skip DSP to save CPU & avoid idle hum.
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

    // Detect preset/parameter change -> arm 15 ms click-free crossfade & smooth parameter glide
    if (st.lastGen != bank.generation) {
        st.lastGen    = bank.generation;
        st.xfadeTotal = bank.xfadeFrames ? bank.xfadeFrames : 720u;
        st.xfadeRem   = st.xfadeTotal;
    }

    const uint32_t laLen = bank.lookaheadFrames;
    const float paramSlew = 0.004f; // ~5 ms smooth parameter glide (zero zipper noise)

    for (uint32_t i = 0; i < numFrames; ++i) {
        const float rawL = interleavedSamples[stereo ? (i * 2u) : i];
        const float rawR = stereo ? interleavedSamples[i * 2u + 1u] : rawL;

        // Smooth live parameter interpolation
        st.curPreamp   += paramSlew * (bank.preampGain    - st.curPreamp);
        st.curBassMix  += paramSlew * (bank.bassMix       - st.curBassMix);
        st.curSideGain += paramSlew * (bank.sideGain      - st.curSideGain);
        st.curXtcAmt   += paramSlew * (bank.xtcAmount     - st.curXtcAmt);
        st.curAmbMix   += paramSlew * (bank.ambienceMix   - st.curAmbMix);
        st.curLeveler  += paramSlew * (bank.levelerAmount - st.curLeveler);

        float l = rawL * st.curPreamp;
        float r = rawR * st.curPreamp;

        const float pWide = 0.5f * (l * l + r * r);
        st.wideRmsEnv += bank.midRel * (pWide - st.wideRmsEnv);
        const float wideRms = kSqrt(st.wideRmsEnv + 1.0e-7f);

        // Stage 1: Speaker Protection High-Pass
        if (bank.hpf.active) {
            l = st.hpf[0].process(l, bank.hpf);
            if (stereo) r = st.hpf[1].process(r, bank.hpf);
        }

        // Stage 2: Dynamic Loudness-Aware Harmonic Virtual Bass (Woofer Excitation)
        if (st.curBassMix > 0.001f) {
            const float loudnessScale = kClamp(1.15f - wideRms * 1.4f, 0.45f, 1.15f);
            const float mono   = 0.5f * (l + r);
            const float sub    = st.bassLp.process(mono, bank.bassExtract);
            const float shaped = kSoftTanh(sub * 2.4f) - sub * 0.55f;
            const float harm   = st.bassBp.process(shaped, bank.bassBandPass) * (st.curBassMix * loudnessScale);
            l += harm;
            r += harm;
        }

        // Stage 3: 10-Band Hybrid Shelf/Peaking EQ + Dialogue + Tweeter Fidelity Sheen
        for (uint32_t b = 0; b < kOpenDolbyEqBands; ++b) {
            if (bank.eq[b].active) {
                l = st.eq[b][0].process(l, bank.eq[b]);
                if (stereo) r = st.eq[b][1].process(r, bank.eq[b]);
            }
        }
        if (bank.dialogue.active) {
            l = st.dialogue[0].process(l, bank.dialogue);
            if (stereo) r = st.dialogue[1].process(r, bank.dialogue);
        }
        if (bank.sheenMix > 0.001f && bank.sheenHp.active) {
            const float hL = st.sheenHp[0].process(l, bank.sheenHp);
            l += kSoftTanh(hL * 1.8f) * bank.sheenMix;
            if (stereo) {
                const float hR = st.sheenHp[1].process(r, bank.sheenHp);
                r += kSoftTanh(hR * 1.8f) * bank.sheenMix;
            }
        }

        // Stage 4 & 5: Phase-Coherent 3-Band LR4 Split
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

        // Stage 4: Dual-Branch Spatial Virtualizer
        // Low (<250 Hz): Bass-Mono tight centering
        // Mid/High (>250 Hz): Direct + Independent Surround-Side Branch (All-Pass + Side DRC + 2-Tap Ambience)
        if (stereo) {
            const float lowMono = 0.5f * (lowL + lowR);
            lowL = 0.78f * lowMono + 0.22f * lowL;
            lowR = 0.78f * lowMono + 0.22f * lowR;

            if (kAbs(st.curSideGain - 1.0f) > 0.005f || bank.allPassCoef1 > 0.01f) {
                const float mMid = 0.5f * (midL + midR);
                float       sMid = 0.5f * (midL - midR);
                if (bank.allPassCoef1 > 0.01f) {
                    sMid = st.sideAllPass1.process(sMid, bank.allPassCoef1);
                }
                if (bank.allPassCoef2 > 0.01f) {
                    sMid = st.sideAllPass2.process(sMid, bank.allPassCoef2);
                }
                // Independent surround-side DRC keeps spatial cues lush without harshness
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

            // Stage 4b: Feedforward Acoustic Crosstalk Cancellation (XTC, ~0.21 ms ITD)
            // Cancels opposite-ear laptop speaker crosstalk in the 250-3500 Hz localization band
            // so the soundstage physically expands well outside the laptop chassis!
            if (st.curXtcAmt > 0.005f) {
                const uint32_t xRd = (st.xtcWriteIdx + kMaxXtcFrames - bank.xtcDelayFrames) & (kMaxXtcFrames - 1u);
                const float dL = st.xtcBufL[xRd];
                const float dR = st.xtcBufR[xRd];
                st.xtcBufL[st.xtcWriteIdx] = midL;
                st.xtcBufR[st.xtcWriteIdx] = midR;
                st.xtcWriteIdx = (st.xtcWriteIdx + 1u) & (kMaxXtcFrames - 1u);

                // Normalize slightly so XTC widens stage without over-boosting center
                const float norm = 1.0f / (1.0f + st.curXtcAmt * 0.35f);
                midL = (midL - st.curXtcAmt * dR) * norm;
                midR = (midR - st.curXtcAmt * dL) * norm;
            }

            // Stage 4c: 4-Tap Stereo 3D Room Early-Reflection Diffuser with damped cross-feedback
            if (st.curAmbMix > 0.001f) {
                const uint32_t iL1 = (st.ambWriteIdx + kMaxAmbienceFrames - bank.ambTapL1) & (kMaxAmbienceFrames - 1u);
                const uint32_t iR1 = (st.ambWriteIdx + kMaxAmbienceFrames - bank.ambTapR1) & (kMaxAmbienceFrames - 1u);
                const uint32_t iL2 = (st.ambWriteIdx + kMaxAmbienceFrames - bank.ambTapL2) & (kMaxAmbienceFrames - 1u);
                const uint32_t iR2 = (st.ambWriteIdx + kMaxAmbienceFrames - bank.ambTapR2) & (kMaxAmbienceFrames - 1u);

                const float wetL = st.ambBufL[iL1] * 0.60f - st.ambBufR[iL2] * 0.40f;
                const float wetR = st.ambBufR[iR1] * 0.60f - st.ambBufL[iR2] * 0.40f;

                // Gentle 1-pole low-pass damping in feedback (~3 kHz warmth, zero metallic ring)
                st.ambDampL += 0.35f * (wetL - st.ambDampL);
                st.ambDampR += 0.35f * (wetR - st.ambDampR);

                st.ambBufL[st.ambWriteIdx] = midL + st.ambDampR * 0.24f;
                st.ambBufR[st.ambWriteIdx] = midR - st.ambDampL * 0.24f;
                st.ambWriteIdx = (st.ambWriteIdx + 1u) & (kMaxAmbienceFrames - 1u);

                midL += wetL * st.curAmbMix;
                midR += wetR * st.curAmbMix;
            }
        }

        // Stage 5: 3-Band LR4 Multiband DRC
        if (st.curLeveler > 0.005f) {
            const float gLow = updateBandDrc(st.drcLow, 0.5f * (lowL * lowL + lowR * lowR),
                                             bank.lowAtk, bank.lowRel, bank.drcSlew,
                                             0.13f, 0.50f, 1.38f, st.curLeveler);
            const float gMid = updateBandDrc(st.drcMid, 0.5f * (midL * midL + midR * midR),
                                             bank.midAtk, bank.midRel, bank.drcSlew,
                                             0.14f, 0.65f, 1.42f, st.curLeveler);
            const float gHi  = updateBandDrc(st.drcHigh, 0.5f * (highL * highL + highR * highR),
                                             bank.hiAtk, bank.hiRel, bank.drcSlew,
                                             0.08f, 0.55f, 1.25f, st.curLeveler);
            lowL  *= gLow; lowR  *= gLow;
            midL  *= gMid; midR  *= gMid;
            highL *= gHi;  highR *= gHi;
        }

        const float preLimL = lowL + midL + highL;
        const float preLimR = stereo ? (lowR + midR + highR) : preLimL;

        // Stage 6a: 2 ms Lookahead Stereo True-Peak Limiter
        const float lookaheadPeak = kAbs(preLimL) > kAbs(preLimR) ? kAbs(preLimL) : kAbs(preLimR);
        constexpr float kLimThresh = 0.89f;
        const float targetPkGain = (lookaheadPeak > kLimThresh) ? (kLimThresh / lookaheadPeak) : 1.0f;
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

        // Stage 6b: Per-Channel Safety Limiter (catches any asymmetric L/R spatial spike)
        auto perChLimit = [&](float x, float &g) -> float {
            const float ax = kAbs(x);
            const float tgt = (ax > 0.92f) ? (0.92f / ax) : 1.0f;
            const float coef = (tgt < g) ? bank.limAttack : bank.limRelease;
            g += coef * (tgt - g);
            return x * g;
        };
        outL = perChLimit(outL, st.chLimGain[0]);
        if (stereo) outR = perChLimit(outR, st.chLimGain[1]);

        // Stage 6c: C1-Continuous Safety Ceiling above 0.94
        auto softCeiling = [](float x) -> float {
            constexpr float kKnee = 0.94f;
            constexpr float kSpan = 0.055f;
            if (x > kKnee)  return  kKnee + kSpan * kSoftTanh((x - kKnee) / kSpan);
            if (x < -kKnee) return -kKnee - kSpan * kSoftTanh((-x - kKnee) / kSpan);
            return x;
        };
        outL = softCeiling(outL);
        if (stereo) outR = softCeiling(outR);

        // Phase-aligned click-free crossfade during preset/EQ transitions:
        // Blend between time-aligned lookahead dry-ish reference and new wet output
        // (zero phase jump since both share the exact same 2 ms lookahead delay!).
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

} // namespace OpenDolby
