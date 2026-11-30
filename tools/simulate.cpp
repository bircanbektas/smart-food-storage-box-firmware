#include <SmartBoxCore.h>
#include "AppConfig.h"
#include <cstdio>

// Runs the demo scenario on the PC: one reading per simulated wake-up,
// two full rounds of the 16-step scenario (32 readings).
int main() {
    smartbox::Monitor monitor(config::kLimits);
    for (uint32_t sequence = 1; sequence <= 32U; ++sequence) {
        const uint32_t now = sequence * 1000U;
        monitor.ingest(smartbox::simulatedSample(now, sequence));
        monitor.tick(now);
        char line[1024];
        if (!smartbox::writeTelemetry(monitor, now, line, sizeof(line))) { return 1; }
        std::puts(line);
    }
}
