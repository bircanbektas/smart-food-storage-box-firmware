#include <SmartBoxCore.h>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace smartbox;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
namespace {
// Same rule as the firmware: 2 readings in a row raise / clear a warning.
Limits limits() { return {0, 8, 0.5F, 20, 95, 3, 2, 2, 5000}; }
Sample sample(uint32_t now, float t = 4, float h = 65) {
    Sample s; s.capturedAtMs = now; s.temperatureC = {t, true}; s.humidityRh = {h, true}; return s;
}
// One reading = one wake-up in the deep-sleep cycle.
void feed(Monitor& m, uint32_t now, float t = 4, float h = 65) { m.ingest(sample(now, t, h)); m.tick(now); }
}

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests{
        // --- configuration ---
        {"no data stays waiting", [] { Monitor m(limits()); m.tick(0); CHECK(m.status() == Status::WaitingForData); }},
        {"invalid threshold order rejected", [] { auto l=limits(); l.temperatureHighC=0; Monitor m(l); m.tick(0); CHECK(m.status()==Status::ConfigurationFault); }},
        {"NaN config rejected", [] { auto l=limits(); l.humidityHighRh=NAN; CHECK(!validLimits(l)); }},
        {"overlapping hysteresis rejected", [] { auto l=limits(); l.temperatureHysteresisC=5; CHECK(!validLimits(l)); }},
        {"zero readings to raise or clear rejected", [] { auto l=limits(); l.readingsToRaise=0; CHECK(!validLimits(l)); l=limits(); l.readingsToClear=0; CHECK(!validLimits(l)); }},
        {"unsafe stale timeout rejected", [] { auto l=limits(); l.staleAfterMs=kHalfTimerRange; CHECK(!validLimits(l)); }},
        // --- warnings need 2 readings in a row ---
        {"normal data monitors", [] { Monitor m(limits()); feed(m,0); CHECK(m.status()==Status::Monitoring); CHECK(m.alarms()==0); }},
        {"exact limits do not trigger", [] { Monitor m(limits()); feed(m,0,8,95); feed(m,1,8,95); CHECK(m.alarms()==0); feed(m,2,0,20); feed(m,3,0,20); CHECK(m.alarms()==0); }},
        {"single hot reading is ignored", [] { Monitor m(limits()); feed(m,0,10); CHECK(m.alarms()==0); feed(m,1,4); feed(m,2,4); CHECK(m.alarms()==0); }},
        {"hot condition raised on 2nd reading", [] { Monitor m(limits()); feed(m,0,10); CHECK(m.alarms()==0); CHECK(m.status()==Status::Monitoring); feed(m,1,10); CHECK(m.alarms()==TemperatureHigh); CHECK(m.status()==Status::Warning); }},
        {"cold condition raised", [] { Monitor m(limits()); feed(m,0,-1); feed(m,1,-1); CHECK(m.alarms()==TemperatureLow); }},
        {"low humidity raised", [] { Monitor m(limits()); feed(m,0,4,10); feed(m,1,4,10); CHECK(m.alarms()==HumidityLow); }},
        {"multiple alarms coexist", [] { Monitor m(limits()); feed(m,0,10,98); feed(m,1,10,98); CHECK(m.alarms()==(TemperatureHigh|HumidityHigh)); }},
        {"hysteresis prevents early clear", [] { Monitor m(limits()); feed(m,0,10); feed(m,1,10); feed(m,2,7.8F); feed(m,3,7.8F); CHECK(m.alarms()==TemperatureHigh); }},
        {"clear needs 2 normal readings", [] { Monitor m(limits()); feed(m,0,10); feed(m,1,10); feed(m,2,7); CHECK(m.alarms()!=0); feed(m,3,7); CHECK(m.alarms()==0); }},
        {"interrupted recovery starts counting again", [] { Monitor m(limits()); feed(m,0,10); feed(m,1,10); feed(m,2,7); feed(m,3,8); feed(m,4,7); CHECK(m.alarms()!=0); feed(m,5,7); CHECK(m.alarms()==0); }},
        {"configurable: 1 reading raises and clears", [] { auto l=limits(); l.readingsToRaise=1; l.readingsToClear=1; Monitor m(l); feed(m,0,10); CHECK(m.alarms()==TemperatureHigh); feed(m,1,4); CHECK(m.alarms()==0); }},
        {"configurable: 3 readings needed", [] { auto l=limits(); l.readingsToRaise=3; Monitor m(l); feed(m,0,10); feed(m,1,10); CHECK(m.alarms()==0); feed(m,2,10); CHECK(m.alarms()==TemperatureHigh); }},
        // --- sensor faults ---
        {"invalid temperature faults immediately", [] { Monitor m(limits()); feed(m,0,NAN); CHECK(m.status()==Status::SensorFault); }},
        {"invalid RH range faults immediately", [] { Monitor m(limits()); feed(m,0,4,101); CHECK(m.status()==Status::SensorFault); }},
        {"sensor validity flag is respected", [] { Monitor m(limits()); auto s=sample(0); s.humidityRh.valid=false; m.ingest(s); m.tick(0); CHECK(m.status()==Status::SensorFault); }},
        {"missing optional sensors do not mask valid environment", [] { Monitor m(limits()); feed(m,0); CHECK(m.status()==Status::Monitoring); }},
        {"sensor fault keeps an active warning", [] { Monitor m(limits()); feed(m,0,10); feed(m,1,10); feed(m,2,NAN); CHECK(m.status()==Status::SensorFault); CHECK(m.alarms()==TemperatureHigh); feed(m,3,7); CHECK(m.alarms()==TemperatureHigh); feed(m,4,7); CHECK(m.alarms()==0); }},
        {"sensor fault breaks a streak", [] { Monitor m(limits()); feed(m,0,10); feed(m,1,NAN); feed(m,2,10); CHECK(m.alarms()==0); feed(m,3,10); CHECK(m.alarms()==TemperatureHigh); }},
        {"stale timeout boundary", [] { Monitor m(limits()); feed(m,0); m.tick(5000); CHECK(m.status()==Status::Monitoring); m.tick(5001); CHECK(m.status()==Status::SensorFault); }},
        {"new sample recovers stale data", [] { Monitor m(limits()); feed(m,0); m.tick(5001); feed(m,6000); CHECK(m.status()==Status::Monitoring); }},
        {"sample age spans millis rollover", [] { Monitor m(limits()); feed(m,0xFFFFFF00U); m.tick(0x00000010U); CHECK(m.status()==Status::Monitoring); m.tick(0x00002000U); CHECK(m.status()==Status::SensorFault); }},
        {"repeated ticks do not count as readings", [] { Monitor m(limits()); feed(m,0,10); m.tick(1); m.tick(2); m.tick(3); CHECK(m.alarms()==0); }},
        // --- deep sleep: save and restore the alarm state ---
        {"streak survives deep sleep (save/restore)", [] { Monitor a(limits()); feed(a,0,10); const MonitorMemory saved=a.memory(); Monitor b(limits()); b.restore(saved); feed(b,0,10); CHECK(b.alarms()==TemperatureHigh); }},
        {"without restore the streak is lost", [] { Monitor a(limits()); feed(a,0,10); Monitor b(limits()); feed(b,0,10); CHECK(b.alarms()==0); }},
        {"active warning survives deep sleep", [] { Monitor a(limits()); feed(a,0,10); feed(a,1,10); Monitor b(limits()); b.restore(a.memory()); feed(b,0,7); CHECK(b.alarms()==TemperatureHigh); }},
        {"zeroed RTC memory means no warning", [] { MonitorMemory zero{}; Monitor m(limits()); m.restore(zero); feed(m,0); CHECK(m.alarms()==0); CHECK(m.status()==Status::Monitoring); }},
        // --- JSON output ---
        {"invalid values serialize as null", [] { Monitor m(limits()); auto s=sample(0,NAN); s.batteryV={INFINITY,true}; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"temperature_c\":null")); CHECK(std::strstr(out,"\"battery_v\":null")); CHECK(!std::strstr(out,"nan")); CHECK(!std::strstr(out,"inf")); }},
        {"short output buffer fails closed", [] { Monitor m(limits()); feed(m,0); char out[12]; CHECK(!writeTelemetry(m,0,out,sizeof(out))); CHECK(out[0]=='\0'); CHECK(!writeTelemetry(m,0,nullptr,0)); }},
        {"unqualified gas is not published as a measurement", [] { Monitor m(limits()); auto s=sample(0); s.gasState=GasState::Warming; s.gasValid=true; s.gasAdc=200; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"raw_adc\":null")); }},
        {"skipped gas cycle is labelled, no value", [] { Monitor m(limits()); auto s=sample(0); s.gasState=GasState::Skipped; s.gasValid=true; s.gasAdc=200; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"state\":\"not_measured_this_cycle\"")); CHECK(std::strstr(out,"\"raw_adc\":null")); }},
        {"demo is labelled and never claims food safety", [] { Monitor m(limits()); m.ingest(simulatedSample(0,1)); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"simulated\":true")); CHECK(std::strstr(out,"\"food_safety_verified\":false")); }},
        // --- MQTT message (backend format v0.2) ---
        {"mqtt json has device_id and trigger after firmware_version", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,MessageInfo{"p11-box-24A1609C2B3C","timer"},out,sizeof(out))); CHECK(std::strstr(out,"\"firmware_version\":\"0.2.0-dev\",\"device_id\":\"p11-box-24A1609C2B3C\",\"trigger\":\"timer\",\"simulated\"")); }},
        {"button trigger is accepted", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,MessageInfo{"box_1","button"},out,sizeof(out))); CHECK(std::strstr(out,"\"trigger\":\"button\"")); }},
        {"invalid device_id or trigger fails closed", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(!writeTelemetry(m,0,MessageInfo{"bad id","timer"},out,sizeof(out))); CHECK(out[0]=='\0'); CHECK(!writeTelemetry(m,0,MessageInfo{"box",nullptr},out,sizeof(out))); CHECK(!writeTelemetry(m,0,MessageInfo{"box","manual"},out,sizeof(out))); }},
        {"device_id rule: 1-64 letters, digits, _ or -", [] { CHECK(validDeviceId("a")); CHECK(validDeviceId("p11-box_X9")); CHECK(validDeviceId(std::string(64,'x').c_str())); CHECK(!validDeviceId(std::string(65,'x').c_str())); CHECK(!validDeviceId("")); CHECK(!validDeviceId(nullptr)); CHECK(!validDeviceId("box/1")); CHECK(!validDeviceId("box\"1")); }},
        {"serial json keeps the old format", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(!std::strstr(out,"device_id")); CHECK(!std::strstr(out,"trigger")); }}
    };
    size_t failures=0;
    for (const auto& test : tests) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
    }
    std::cout << tests.size()-failures << '/' << tests.size() << " tests passed\n";
    return failures ? 1 : 0;
}
