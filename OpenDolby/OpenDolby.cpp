//
//  OpenDolby.cpp
//  OpenDolby
//

#include "OpenDolby.hpp"
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <pexpert/pexpert.h>

// ============================================================================
// OpenDolbyService
// ============================================================================
#define super IOService
OSDefineMetaClassAndStructors(OpenDolbyService, IOService)

void OpenDolbyService::dspProcessOutputThunk(void *ctx, bool isExternal, float *samples,
                                             uint32_t frames, uint32_t channels, uint32_t sampleRate) {
    auto *self = static_cast<OpenDolbyService *>(ctx);
    if (self) {
        self->mDsp.processOutput(isExternal, samples, frames, channels, sampleRate);
    }
}

void OpenDolbyService::dspProcessInputThunk(void *ctx, bool isExternal, float *samples,
                                            uint32_t frames, uint32_t channels, uint32_t sampleRate) {
    auto *self = static_cast<OpenDolbyService *>(ctx);
    if (self) {
        self->mDsp.processInput(isExternal, samples, frames, channels, sampleRate);
    }
}

void OpenDolbyService::dspResetThunk(void *ctx, bool isInput, bool isExternal, uint32_t sampleRate) {
    auto *self = static_cast<OpenDolbyService *>(ctx);
    if (!self) return;
    if (isInput) {
        self->mDsp.resetMic(sampleRate);
    } else {
        self->mDsp.resetEndpoint(isExternal, sampleRate);
    }
}

void OpenDolbyService::loadBootConfig() {
    OpenDolbyConfig cfg{};
    OpenDolby::DspProcessor::fillDefaultConfig(cfg, kOpenDolbyPresetDynamic);

    // 1. Check Info.plist baked-in defaults
    if (auto *pNum = OSDynamicCast(OSNumber, getProperty("OpenDolbyDefaultPreset"))) {
        const uint32_t pid = pNum->unsigned32BitValue();
        if (pid <= kOpenDolbyPresetNight) {
            OpenDolby::DspProcessor::fillDefaultConfig(cfg, static_cast<OpenDolbyPresetId>(pid));
        }
    }
    if (auto *spkEn = OSDynamicCast(OSBoolean, getProperty("OpenDolbySpeakerEnabled"))) {
        cfg.speaker.enabled = spkEn->isTrue() ? 1u : 0u;
    }
    if (auto *hpEn = OSDynamicCast(OSBoolean, getProperty("OpenDolbyHeadphoneEnabled"))) {
        cfg.headphone.enabled = hpEn->isTrue() ? 1u : 0u;
    }

    // 2. Check persisted NVRAM binary blob ("opendolby-cfg") written by OpenDolby.app
    if (IORegistryEntry *opts = IORegistryEntry::fromPath("/options", gIODTPlane)) {
        if (OSObject *rawObj = opts->copyProperty("opendolby-cfg")) {
            if (auto *data = OSDynamicCast(OSData, rawObj)) {
                if (data->getLength() == sizeof(OpenDolbyConfig)) {
                    OpenDolbyConfig nvCfg{};
                    memcpy(&nvCfg, data->getBytesNoCopy(), sizeof(OpenDolbyConfig));
                    if (OpenDolby::DspProcessor::validateConfig(nvCfg)) {
                        cfg = nvCfg;
                        IOLog("OpenDolby: loaded persisted boot config from NVRAM\n");
                    }
                }
            }
            rawObj->release();
        }
        opts->release();
    }

    // 3. Boot-args override (highest priority for quick troubleshooting)
    uint32_t offArg = 0;
    if (PE_parse_boot_argn("opendolby_off", &offArg, sizeof(offArg)) && offArg != 0) {
        cfg.speaker.enabled   = 0u;
        cfg.headphone.enabled = 0u;
        IOLog("OpenDolby: bypassed via opendolby_off=1 boot-arg\n");
    } else {
        uint32_t presetArg = 0;
        if (PE_parse_boot_argn("opendolby_preset", &presetArg, sizeof(presetArg)) &&
            presetArg <= kOpenDolbyPresetNight) {
            OpenDolby::DspProcessor::fillPresetEndpoint(
                cfg.speaker, static_cast<OpenDolbyPresetId>(presetArg), false);
            IOLog("OpenDolby: speaker preset overridden to %u via boot-arg\n", presetArg);
        }
    }

    mDsp.setConfig(cfg);
}

void OpenDolbyService::publishProperties() {
    OpenDolbyConfig cfg{};
    mDsp.getConfig(cfg);
    setProperty("OpenDolbyAttached", mAttached);
    setProperty("OpenDolbySpeakerEnabled", cfg.speaker.enabled != 0);
    setProperty("OpenDolbySpeakerPreset", static_cast<uint64_t>(cfg.speaker.presetId), 32);
    setProperty("OpenDolbyHeadphoneEnabled", cfg.headphone.enabled != 0);
    setProperty("OpenDolbyHeadphonePreset", static_cast<uint64_t>(cfg.headphone.presetId), 32);
}

bool OpenDolbyService::start(IOService *provider) {
    if (!super::start(provider)) return false;

    mLock = IOLockAlloc();
    if (!mLock) return false;

    mHook.version       = OpenHDA::kOpenHDADspHookVersion;
    mHook.structSize    = sizeof(OpenHDA::OpenHDADspHook);
    mHook.name          = "OpenDolby DSP v19";
    mHook.context       = this;
    mHook.processOutput = &OpenDolbyService::dspProcessOutputThunk;
    mHook.processInput  = &OpenDolbyService::dspProcessInputThunk;
    mHook.resetState    = &OpenDolbyService::dspResetThunk;

    loadBootConfig();
    publishProperties();

    // Watch for OpenHDABootDriver regardless of kext load order
    OSDictionary *matchDict = IOService::serviceMatching("OpenHDABootDriver");
    if (matchDict) {
        mMatchNotif = IOService::addMatchingNotification(
            gIOMatchedNotification,
            matchDict,
            &OpenDolbyService::onOpenHdaMatched,
            this,
            nullptr,
            0
        );
        matchDict->release();
    }

    registerService();
    IOLog("OpenDolby: service started (waiting/attaching to OpenHDABootDriver)\n");
    return true;
}

bool OpenDolbyService::onOpenHdaMatched(void *target, void *, IOService *newService, IONotifier *) {
    auto *self = OSDynamicCast(OpenDolbyService, reinterpret_cast<OSObject *>(target));
    if (self && newService) {
        self->attachToOpenHda(newService);
    }
    return true;
}

void OpenDolbyService::attachToOpenHda(IOService *hdaService) {
    if (!hdaService || !mLock) return;
    IOLockLock(mLock);
    if (mAttached) {
        IOLockUnlock(mLock);
        return;
    }
    const IOReturn ret = hdaService->callPlatformFunction(
        OpenHDA::kOpenHDARegisterDspHookFunc,
        false,
        &mHook, nullptr, nullptr, nullptr
    );
    if (ret == kIOReturnSuccess) {
        mHdaService = hdaService;
        mHdaService->retain();
        mAttached = true;
        IOLog("OpenDolby: attached to OpenHDABootDriver successfully\n");
    } else {
        IOLog("OpenDolby: failed to register DSP hook on OpenHDABootDriver (0x%x)\n", ret);
    }
    IOLockUnlock(mLock);
    publishProperties();
}

void OpenDolbyService::detachFromOpenHda() {
    if (!mLock) return;
    IOLockLock(mLock);
    if (mAttached && mHdaService) {
        mHdaService->callPlatformFunction(
            OpenHDA::kOpenHDAUnregisterDspHookFunc,
            false,
            &mHook, nullptr, nullptr, nullptr
        );
        mHdaService->release();
        mHdaService = nullptr;
        mAttached = false;
    }
    IOLockUnlock(mLock);
    publishProperties();
}

void OpenDolbyService::stop(IOService *provider) {
    if (mMatchNotif) {
        mMatchNotif->remove();
        mMatchNotif = nullptr;
    }
    detachFromOpenHda();
    super::stop(provider);
}

void OpenDolbyService::free() {
    if (mLock) {
        IOLockFree(mLock);
        mLock = nullptr;
    }
    super::free();
}

void OpenDolbyService::getConfig(OpenDolbyConfig &outCfg) {
    if (mLock) IOLockLock(mLock);
    mDsp.getConfig(outCfg);
    if (mLock) IOLockUnlock(mLock);
}

bool OpenDolbyService::setConfig(const OpenDolbyConfig &cfg) {
    if (!OpenDolby::DspProcessor::validateConfig(cfg)) return false;
    if (mLock) IOLockLock(mLock);
    mDsp.setConfig(cfg);
    if (mLock) IOLockUnlock(mLock);
    publishProperties();
    return true;
}

bool OpenDolbyService::applyPreset(bool isHeadphone, OpenDolbyPresetId preset) {
    if (preset > kOpenDolbyPresetCustom) return false;
    if (mLock) IOLockLock(mLock);
    mDsp.applyPreset(isHeadphone, preset);
    if (mLock) IOLockUnlock(mLock);
    publishProperties();
    return true;
}

void OpenDolbyService::getStatus(OpenDolbyStatus &outStatus) {
    outStatus.magic           = kOpenDolbyConfigMagic;
    outStatus.version         = kOpenDolbyConfigVersion;
    outStatus.hookAttached    = mAttached ? 1u : 0u;
    outStatus.lastSampleRate  = mDsp.lastSampleRate();
    outStatus.speakerFrames   = mDsp.speakerFrames();
    outStatus.headphoneFrames = mDsp.headphoneFrames();
    outStatus.micFrames       = mDsp.micFrames();
}

// ============================================================================
// OpenDolbyUserClient
// ============================================================================
#undef super
#define super IOUserClient
OSDefineMetaClassAndStructors(OpenDolbyUserClient, IOUserClient)

bool OpenDolbyUserClient::start(IOService *provider) {
    if (!super::start(provider)) return false;
    mOwner = OSDynamicCast(OpenDolbyService, provider);
    return mOwner != nullptr;
}

IOReturn OpenDolbyUserClient::clientClose() {
    terminate();
    return kIOReturnSuccess;
}

IOReturn OpenDolbyUserClient::externalMethod(uint32_t selector,
                                             IOExternalMethodArguments *args,
                                             IOExternalMethodDispatch *,
                                             OSObject *,
                                             void *) {
    if (!mOwner || !args) return kIOReturnNotReady;

    switch (selector) {
        case kOpenDolbySelGetConfig: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(OpenDolbyConfig)) {
                return kIOReturnBadArgument;
            }
            OpenDolbyConfig cfg{};
            mOwner->getConfig(cfg);
            memcpy(args->structureOutput, &cfg, sizeof(OpenDolbyConfig));
            args->structureOutputSize = sizeof(OpenDolbyConfig);
            return kIOReturnSuccess;
        }

        case kOpenDolbySelSetConfig: {
            if (!args->structureInput || args->structureInputSize < sizeof(OpenDolbyConfig)) {
                return kIOReturnBadArgument;
            }
            OpenDolbyConfig cfg{};
            memcpy(&cfg, args->structureInput, sizeof(OpenDolbyConfig));
            return mOwner->setConfig(cfg) ? kIOReturnSuccess : kIOReturnBadArgument;
        }

        case kOpenDolbySelApplyPreset: {
            if (args->scalarInputCount < 2) return kIOReturnBadArgument;
            const bool isHp = (args->scalarInput[0] != 0);
            const auto pid  = static_cast<OpenDolbyPresetId>(args->scalarInput[1]);
            return mOwner->applyPreset(isHp, pid) ? kIOReturnSuccess : kIOReturnBadArgument;
        }

        case kOpenDolbySelGetStatus: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(OpenDolbyStatus)) {
                return kIOReturnBadArgument;
            }
            OpenDolbyStatus st{};
            mOwner->getStatus(st);
            memcpy(args->structureOutput, &st, sizeof(OpenDolbyStatus));
            args->structureOutputSize = sizeof(OpenDolbyStatus);
            return kIOReturnSuccess;
        }

        default:
            return kIOReturnUnsupported;
    }
}
