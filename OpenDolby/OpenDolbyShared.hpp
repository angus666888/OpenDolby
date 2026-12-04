//
//  OpenDolbyShared.hpp
//  OpenDolby (v8 — Dolby DAX3 + Boom 3D + DTS/SRS + Creative SBX + Nahimic Mic)
//
//  Shared POD ABI between OpenDolby.kext (IOUserClient) and OpenDolbyApp.
//

#ifndef OPENDOLBY_SHARED_HPP
#define OPENDOLBY_SHARED_HPP

#include <stdint.h>

static constexpr uint32_t kOpenDolbyConfigMagic   = 0x4F444C42u; // 'ODLB'
static constexpr uint32_t kOpenDolbyConfigVersion = 3u;
static constexpr uint32_t kOpenDolbyEqBands       = 10u;

enum OpenDolbyPresetId : uint32_t {
    kOpenDolbyPresetFlat    = 0,
    kOpenDolbyPresetDynamic = 1,
    kOpenDolbyPresetGaming  = 2,
    kOpenDolbyPresetMovie   = 3,
    kOpenDolbyPresetMusic   = 4,
    kOpenDolbyPresetVoice   = 5,
    kOpenDolbyPresetScout   = 6, // Creative Scout Mode (FPS footsteps / reloads)
    kOpenDolbyPresetNight   = 7, // Creative Night Mode (tame explosions + clear dialogue)
    kOpenDolbyPresetCustom  = 8,
};

enum OpenDolbyUserClientSelector : uint32_t {
    kOpenDolbySelGetConfig   = 0,
    kOpenDolbySelSetConfig   = 1,
    kOpenDolbySelApplyPreset = 2,
    kOpenDolbySelGetStatus   = 3,
    kOpenDolbySelCount       = 4,
};

struct OpenDolbyEndpointConfig {
    uint8_t  enabled;            // 0 = bypass, 1 = active
    uint8_t  presetId;           // OpenDolbyPresetId
    uint16_t hpfHz;              // High-pass protection cutoff (0 = off, 75..150 Hz for speakers)
    int16_t  eqTenthsDb[10];     // 10-band hybrid Shelf/Peaking EQ (-120..+120 => -12.0..+12.0 dB)
    uint8_t  bassEnhance;        // 0..100: DTS TruBass 2nd+3rd harmonic virtual bass
    uint8_t  stereoWidth;        // 0..100: 50=neutral, >50 activates XTC + TruSurround + 3D Diffuser
    uint8_t  dialogueEnhance;    // 0..100: Dialogue clarity + DTS Definition transient detail
    uint8_t  volumeLeveler;      // 0..100: 3-band LR4 Multiband DRC + Loudness
    int16_t  preampTenthsDb;     // -120..+120 (-12.0..+12.0 dB)
    uint8_t  crystalizer;        // 0..100: Creative SBX Crystalizer full-band transient punch
    uint8_t  binauralCrossfeed;  // 0..100: DTS Headphone:X binaural crossfeed (headphone endpoint)
    uint8_t  tubeWarmth;         // 0..100: ViPER AnalogX / 6N1J even-harmonic tube warmth
    uint8_t  reserved[3];
};

struct OpenDolbyMicConfig {
    uint8_t  enabled;            // 0 = bypass, 1 = active
    uint8_t  noiseGate;          // 0..100: Nahimic-style adaptive fan/ambient noise gate
    uint8_t  voiceClarity;       // 0..100: Vocal presence EQ + speech stabilizer
    uint8_t  reserved;
};

struct OpenDolbyConfig {
    uint32_t                magic;     // kOpenDolbyConfigMagic
    uint32_t                version;   // kOpenDolbyConfigVersion (2)
    OpenDolbyEndpointConfig speaker;
    OpenDolbyEndpointConfig headphone;
    OpenDolbyMicConfig      mic;
};

struct OpenDolbyStatus {
    uint32_t magic;
    uint32_t version;
    uint32_t hookAttached;       // 1 if attached to OpenHDABootDriver
    uint32_t lastSampleRate;
    uint64_t speakerFrames;
    uint64_t headphoneFrames;
    uint64_t micFrames;
};

#endif // OPENDOLBY_SHARED_HPP
