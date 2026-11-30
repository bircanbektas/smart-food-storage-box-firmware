#pragma once
#include <SmartBoxCore.h>
#include "DeviceConfig.h"
#if SMARTBOX_WIFI
#include <WebServer.h>
#endif

class NetworkService {
public:
    void begin();
    void tick(const smartbox::Monitor& monitor, uint32_t now);
private:
#if SMARTBOX_WIFI
    WebServer server_{80};
    const smartbox::Monitor* monitor_ = nullptr;
    bool configured_ = false;
    bool connecting_ = false;
    bool serving_ = false;
    uint32_t lastAttemptMs_ = 0;
#endif
};
