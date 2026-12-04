//
//  OpenDolby.hpp
//  OpenDolby
//
//  Independent macOS kernel extension that attaches to OpenHDABootDriver at
//  runtime via callPlatformFunction (zero static link dep on OpenHDA.kext)
//  and exposes OpenDolbyUserClient for live tuning from OpenDolby.app.
//

#ifndef OPENDOLBY_HPP
#define OPENDOLBY_HPP

#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLocks.h>
#include "OpenHDADspHook.hpp"
#include "OpenDolbyDSP.hpp"

class OpenDolbyService : public IOService {
    OSDeclareDefaultStructors(OpenDolbyService)

public:
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual void free() override;

    // Called by OpenDolbyUserClient
    void getConfig(OpenDolbyConfig &outCfg);
    bool setConfig(const OpenDolbyConfig &cfg);
    bool applyPreset(bool isHeadphone, OpenDolbyPresetId preset);
    void getStatus(OpenDolbyStatus &outStatus);

private:
    static bool onOpenHdaMatched(void *target, void *refCon, IOService *newService, IONotifier *notifier);
    static void dspProcessOutputThunk(void *ctx, bool isExternal, float *samples,
                                      uint32_t frames, uint32_t channels, uint32_t sampleRate);
    static void dspProcessInputThunk(void *ctx, bool isExternal, float *samples,
                                     uint32_t frames, uint32_t channels, uint32_t sampleRate);
    static void dspResetThunk(void *ctx, bool isInput, bool isExternal, uint32_t sampleRate);

    void attachToOpenHda(IOService *hdaService);
    void detachFromOpenHda();
    void loadBootConfig();
    void publishProperties();

    IOLock                   *mLock       = nullptr;
    IONotifier               *mMatchNotif = nullptr;
    IOService                *mHdaService = nullptr;
    OpenHDA::OpenHDADspHook   mHook{};
    OpenDolby::DspProcessor   mDsp{};
    bool                      mAttached   = false;
};

class OpenDolbyUserClient : public IOUserClient {
    OSDeclareDefaultStructors(OpenDolbyUserClient)

public:
    virtual bool start(IOService *provider) override;
    virtual IOReturn clientClose() override;
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *args,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) override;

private:
    OpenDolbyService *mOwner = nullptr;
};

#endif // OPENDOLBY_HPP
