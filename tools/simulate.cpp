#include <SmartBoxCore.h>
#include "AppConfig.h"
#include <cstdio>

int main() {
    smartbox::Monitor monitor(config::kLimits);
    for (uint32_t now=0, sequence=1; now<=160000U; now+=1000U, ++sequence) {
        monitor.ingest(smartbox::simulatedSample(now,sequence));
        monitor.tick(now);
        char line[1024];
        if (!smartbox::writeTelemetry(monitor,now,line,sizeof(line))) { return 1; }
        std::puts(line);
    }
}
