#include <SmartBoxCore.h>
#include <OfflineQueue.h>
#include <BatteryPercent.h>
#include <cmath>
#include <cstdio>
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
// Gas helpers: a normal temperature/humidity reading plus an MQ-135 value.
void gas(Monitor& m, uint32_t now, uint16_t adc) {
    Sample s = sample(now); s.gasState = GasState::RawOnly; s.gasValid = true; s.gasAdc = adc; m.ingest(s); m.tick(now);
}
void skip(Monitor& m, uint32_t now) { Sample s = sample(now); s.gasState = GasState::Skipped; m.ingest(s); m.tick(now); }
void gasFault(Monitor& m, uint32_t now) { Sample s = sample(now); s.gasState = GasState::Fault; m.ingest(s); m.tick(now); }
void learn(Monitor& m) { gas(m, 0, 1000); gas(m, 1, 1000); gas(m, 2, 1000); } // baseline = 1000
bool near(float a, float b) { return std::fabs(a - b) < 0.5F; }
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
        {"mqtt json has device_id and trigger after firmware_version", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,MessageInfo{"p11-box-24A1609C2B3C","timer"},out,sizeof(out))); CHECK(std::strstr(out,"\"firmware_version\":\"0.3.0-dev\",\"device_id\":\"p11-box-24A1609C2B3C\",\"trigger\":\"timer\",\"simulated\"")); }},
        {"button trigger is accepted", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,MessageInfo{"box_1","button"},out,sizeof(out))); CHECK(std::strstr(out,"\"trigger\":\"button\"")); }},
        {"invalid device_id or trigger fails closed", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(!writeTelemetry(m,0,MessageInfo{"bad id","timer"},out,sizeof(out))); CHECK(out[0]=='\0'); CHECK(!writeTelemetry(m,0,MessageInfo{"box",nullptr},out,sizeof(out))); CHECK(!writeTelemetry(m,0,MessageInfo{"box","manual"},out,sizeof(out))); }},
        {"device_id rule: 1-64 letters, digits, _ or -", [] { CHECK(validDeviceId("a")); CHECK(validDeviceId("p11-box_X9")); CHECK(validDeviceId(std::string(64,'x').c_str())); CHECK(!validDeviceId(std::string(65,'x').c_str())); CHECK(!validDeviceId("")); CHECK(!validDeviceId(nullptr)); CHECK(!validDeviceId("box/1")); CHECK(!validDeviceId("box\"1")); }},
        {"serial json keeps the old format", [] { Monitor m(limits()); feed(m,0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(!std::strstr(out,"device_id")); CHECK(!std::strstr(out,"trigger")); }},
        // --- "gas rising" rule (moving baseline, Week 6) ---
        {"gas: first 3 readings only learn the baseline", [] { Monitor m(limits()); gas(m,0,1000); gas(m,1,2000); CHECK(!m.gasBaselineReady()); char out[1024]; CHECK(writeTelemetry(m,1,out,sizeof(out))); CHECK(std::strstr(out,"\"baseline_adc\":null")); gas(m,2,3000); CHECK(m.gasBaselineReady()); CHECK(near(m.gasBaseline(),2000)); CHECK(m.alarms()==0); CHECK(writeTelemetry(m,2,out,sizeof(out))); CHECK(std::strstr(out,"\"baseline_adc\":2000")); }},
        {"gas: single high reading is ignored", [] { Monitor m(limits()); learn(m); gas(m,10,1400); CHECK(m.alarms()==0); gas(m,11,1000); gas(m,12,1400); CHECK(m.alarms()==0); }},
        {"gas: +30 % twice in a row raises GasRising (mask 16)", [] { Monitor m(limits()); learn(m); gas(m,10,1350); gas(m,11,1350); CHECK(m.alarms()==GasRising); CHECK(m.alarms()==16); CHECK(m.status()==Status::Warning); }},
        {"gas: exactly +30 % does not trigger", [] { Monitor m(limits()); learn(m); gas(m,10,1300); gas(m,11,1300); CHECK(m.alarms()==0); }},
        {"gas: hysteresis, +25 % does not clear, 2x <= +20 % clears", [] { Monitor m(limits()); learn(m); gas(m,10,1500); gas(m,11,1500); gas(m,12,1250); gas(m,13,1250); CHECK(m.alarms()==GasRising); gas(m,14,1100); CHECK(m.alarms()==GasRising); gas(m,15,1100); CHECK(m.alarms()==0); }},
        {"gas: baseline frozen while gas is high", [] { Monitor m(limits()); learn(m); gas(m,10,1500); CHECK(near(m.gasBaseline(),1000)); gas(m,11,1500); for (int i=0;i<10;++i) gas(m,12+i,1500); CHECK(near(m.gasBaseline(),1000)); CHECK(m.alarms()==GasRising); }},
        {"gas: slow drift (+1 % per reading) is followed, no warning", [] { Monitor m(limits()); learn(m); float level=1000; for (int i=0;i<80;++i) { level*=1.01F; gas(m,10+i,static_cast<uint16_t>(level)); CHECK(m.alarms()==0); } CHECK(m.gasBaseline()>1900); }},
        {"gas: steady rise (+5 % per reading) is caught", [] { Monitor m(limits()); learn(m); float level=1000; for (int i=0;i<20;++i) { level*=1.05F; gas(m,10+i,static_cast<uint16_t>(level)); } CHECK(m.alarms()==GasRising); }},
        {"gas: skipped wake-up keeps the streak, fault breaks it", [] { Monitor m(limits()); learn(m); gas(m,10,1400); skip(m,11); gas(m,12,1400); CHECK(m.alarms()==GasRising); Monitor n(limits()); learn(n); gas(n,10,1400); gasFault(n,11); gas(n,12,1400); CHECK(n.alarms()==0); }},
        {"gas: warm-up readings are not learned (bench 22.12.2026)", [] { Monitor m(limits()); for (uint16_t v : {1360, 1229, 1052, 628}) { Sample s=sample(0); s.gasState=GasState::Warming; s.gasValid=true; s.gasAdc=v; m.ingest(s); m.tick(0); } CHECK(!m.gasBaselineReady()); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"state\":\"warming\"")); CHECK(std::strstr(out,"\"raw_adc\":null")); CHECK(std::strstr(out,"\"baseline_adc\":null")); gas(m,1,70); gas(m,2,72); gas(m,3,68); CHECK(m.gasBaselineReady()); CHECK(near(m.gasBaseline(),70)); gas(m,4,1446); gas(m,5,1353); CHECK(m.alarms()==GasRising); }},
        {"gas: saturated or zero ADC is not a measurement", [] { Monitor m(limits()); gas(m,0,4095); gas(m,1,0); CHECK(!m.gasBaselineReady()); }},
        {"gas: baseline and streak survive deep sleep", [] { Monitor a(limits()); learn(a); gas(a,10,1400); const MonitorMemory saved=a.memory(); Monitor b(limits()); b.restore(saved); CHECK(b.gasBaselineReady()); CHECK(near(b.gasBaseline(),1000)); gas(b,11,1400); CHECK(b.alarms()==GasRising); }},
        {"gas: damaged RTC baseline is learned again", [] { Monitor a(limits()); learn(a); MonitorMemory bad=a.memory(); bad.gasBaseline=NAN; Monitor b(limits()); b.restore(bad); CHECK(!b.gasBaselineReady()); MonitorMemory zero{}; Monitor c(limits()); c.restore(zero); CHECK(!c.gasBaselineReady()); }},
        {"gas: warning kept during a temperature sensor fault", [] { Monitor m(limits()); learn(m); gas(m,10,1400); gas(m,11,1400); auto s=sample(12,NAN); s.gasState=GasState::RawOnly; s.gasValid=true; s.gasAdc=1400; m.ingest(s); m.tick(12); CHECK(m.status()==Status::SensorFault); CHECK(m.alarms()==GasRising); }},
        {"gas: invalid gas settings rejected", [] { auto l=limits(); l.gasClearRatio=l.gasRiseRatio; CHECK(!validLimits(l)); l=limits(); l.gasRiseRatio=0; CHECK(!validLimits(l)); l=limits(); l.gasLearnReadings=0; CHECK(!validLimits(l)); l=limits(); l.gasBaselineWeight=NAN; CHECK(!validLimits(l)); }},
        {"battery: percent follows the table in 5 % steps", [] { CHECK(batteryPercent(4.25F)==100); CHECK(batteryPercent(4.20F)==100); CHECK(batteryPercent(4.07F)==85); CHECK(batteryPercent(3.84F)==50); CHECK(batteryPercent(3.30F)==0); CHECK(batteryPercent(2.5F)==0); CHECK(batteryPercent(NAN)==0); int last=0; for (float v=3.0F; v<4.3F; v+=0.01F) { const int p=batteryPercent(v); CHECK(p>=last && p<=100 && p%5==0); last=p; } }},
        // --- offline queue (readings that could not be sent, 27.12.2026) ---
        {"queue: readings come out oldest first", [] { OfflineQueue q{}; CHECK(queueEmpty(q)); CHECK(queuePush(q,"{\"a\":1}",10)); CHECK(queuePush(q,"{\"a\":2}",20)); CHECK(q.count==2); CHECK(std::strcmp(queueOldest(q).json,"{\"a\":1}")==0); CHECK(queueOldest(q).capturedUs==10); queuePop(q); CHECK(std::strcmp(queueOldest(q).json,"{\"a\":2}")==0); queuePop(q); CHECK(queueEmpty(q)); queuePop(q); CHECK(queueEmpty(q)); }},
        {"queue: when full the oldest reading is dropped", [] { OfflineQueue q{}; char j[16]; for (int i=0;i<static_cast<int>(kQueueSlots)+2;++i) { std::snprintf(j,sizeof(j),"{\"n\":%d}",i); CHECK(queuePush(q,j,i)); } CHECK(q.count==kQueueSlots); CHECK(q.dropped==2); CHECK(std::strcmp(queueOldest(q).json,"{\"n\":2}")==0); for (size_t i=0;i<kQueueSlots;++i) queuePop(q); CHECK(queueEmpty(q)); CHECK(queuePush(q,"{\"n\":9}",9)); CHECK(std::strcmp(queueOldest(q).json,"{\"n\":9}")==0); }},
        {"queue: a message that is too long is not stored", [] { OfflineQueue q{}; std::string big(kQueuedJsonMax,'x'); CHECK(!queuePush(q,big.c_str(),0)); CHECK(queueEmpty(q)); }},
        {"queue: sample_age_ms is rewritten to the real age", [] { char out[128]; CHECK(withAge("{\"x\":1,\"sample_age_ms\":12,\"t\":4}",900000,out,sizeof(out))); CHECK(std::strcmp(out,"{\"x\":1,\"sample_age_ms\":900000,\"t\":4}")==0); CHECK(withAge("{\"sample_age_ms\":null}",5,out,sizeof(out))); CHECK(std::strcmp(out,"{\"sample_age_ms\":5}")==0); CHECK(!withAge("{\"x\":1}",5,out,sizeof(out))); char tiny[8]; CHECK(!withAge("{\"sample_age_ms\":1}",5,tiny,sizeof(tiny))); CHECK(tiny[0]=='\0'); }},
        {"queue: the longest real MQTT message fits a slot", [] { Monitor m(limits()); learn(m); Sample s=sample(0,-12.34F,100); s.sequence=4294967295U; s.pressureHpa={1013.25F,true}; s.batteryV={3.95F,true}; s.gasState=GasState::RawOnly; s.gasValid=true; s.gasAdc=4094; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,4294967295U,MessageInfo{"p11-box-08A6F747F610","button"},out,sizeof(out))); char aged[1024]; CHECK(withAge(out,4294967295U,aged,sizeof(aged))); CHECK(std::strlen(aged)<kQueuedJsonMax); OfflineQueue q{}; CHECK(queuePush(q,aged,0)); }}
    };
    size_t failures=0;
    for (const auto& test : tests) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
    }
    std::cout << tests.size()-failures << '/' << tests.size() << " tests passed\n";
    return failures ? 1 : 0;
}
