//
//  OpenDolbyShared.hpp
//  OpenDolby
//
//  Shared POD ABI between OpenDolby.kext (IOUserClient) and OpenDolby.app.
//

#ifndef OPENDOLBY_SHARED_HPP
#define OPENDOLBY_SHARED_HPP

#include <stdint.h>

static constexpr uint32_t kOpenDolbyConfigMagic   = 0x4F444C42u; // 'ODLB'
static constexpr uint32_t kOpenDolbyConfigVersion = 1u;
static constexpr uint32_t kOpenDolbyEqBands       = 10u;

enum OpenDolbyPresetId : uint32_t {
    kOpenDolbyPresetFlat    = 0,
    kOpenDolbyPresetDynamic = 1,
    kOpenDolbyPresetGaming  = 2,
    kOpenDolbyPresetMovie   = 3,
    kOpenDolbyPresetMusic   = 4,
    kOpenDolbyPresetVoice   = 5,
    kOpenDolbyPresetCustom  = 6,
};

enum OpenDolbyUserClientSelector : uint32_t {
    kOpenDolbySelGetConfig   = 0,
    kOpenDolbySelSetConfig   = 1,
    kOpenDolbySelApplyPreset = 2,
    kOpenDolbySelGetStatus   = 3,
    kOpenDolbySelCount       = 4,
};

// Fixed-point integer parameters (0.1 dB / 0..100 percent) so struct layout is
// identical across C++ kernel & Swift user-space with zero float ABI ambiguity.
struct OpenDolbyEndpointConfig {
    uint8_t  enabled;            // 0 = bypass, 1 = active
    uint8_t  presetId;           // OpenDolbyPresetId
    uint16_t hpfHz;              // High-pass protection cutoff (0 = off, typical 75..90 Hz for laptop speakers)
    int16_t  eqTenthsDb[10];     // 10-band EQ in 0.1 dB steps (-120 .. +120 => -12.0 .. +12.0 dB)
                                 // Bands: 31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 Hz
    uint8_t  bassEnhance;        // 0..100: Psychoacoustic 2nd/3rd harmonic virtual bass
    uint8_t  stereoWidth;        // 0..100: 50 = 1.0x neutral, 75 = 1.5x wide, 100 = 2.0x ultra-wide
    uint8_t  dialogueEnhance;    // 0..100: 1.5-4 kHz vocal/footstep clarity boost
    uint8_t  volumeLeveler;      // 0..100: Adaptive RMS loudness leveling + soft limiter
    int16_t  preampTenthsDb;     // -120 .. +120 (-12.0 .. +12.0 dB)
    uint16_t reserved;
};

struct OpenDolbyConfig {
    uint32_t                magic;     // kOpenDolbyConfigMagic
    uint32_t                version;   // kOpenDolbyConfigVersion
    OpenDolbyEndpointConfig speaker;
    OpenDolbyEndpointConfig headphone;
};

struct OpenDolbyStatus {
    uint32_t magic;
    uint32_t version;
    uint32_t hookAttached;       // 1 if attached to OpenHDABootDriver
    uint32_t lastSampleRate;
    uint64_t speakerFrames;
    uint64_t headphoneFrames;
};

#endif // OPENDOLBY_SHARED_HPP
