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
Limits limits() { return {0, 8, 0.5F, 20, 95, 3, 1000, 500, 5000}; }
Sample sample(uint32_t now, float t = 4, float h = 65) {
    Sample s; s.capturedAtMs = now; s.temperatureC = {t, true}; s.humidityRh = {h, true}; return s;
}
void feed(Monitor& m, uint32_t now, float t = 4, float h = 65) { m.ingest(sample(now, t, h)); m.tick(now); }
}

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests{
        {"no data stays waiting", [] { Monitor m(limits()); m.tick(0); CHECK(m.status() == Status::WaitingForData); }},
        {"invalid threshold order rejected", [] { auto l=limits(); l.temperatureHighC=0; Monitor m(l); m.tick(0); CHECK(m.status()==Status::ConfigurationFault); }},
        {"NaN config rejected", [] { auto l=limits(); l.humidityHighRh=NAN; CHECK(!validLimits(l)); }},
        {"overlapping hysteresis rejected", [] { auto l=limits(); l.temperatureHysteresisC=5; CHECK(!validLimits(l)); }},
        {"unsafe timer interval rejected", [] { auto l=limits(); l.staleAfterMs=kHalfTimerRange; CHECK(!validLimits(l)); }},
        {"normal data monitors", [] { Monitor m(limits()); feed(m,0); CHECK(m.status()==Status::Monitoring); CHECK(m.alarms()==0); }},
        {"exact limits do not trigger", [] { Monitor m(limits()); feed(m,0,8,95); feed(m,1001,8,95); CHECK(m.alarms()==0); feed(m,2000,0,20); feed(m,3001,0,20); CHECK(m.alarms()==0); }},
        {"short spike is filtered", [] { Monitor m(limits()); feed(m,0,10); feed(m,999,4); feed(m,2000,4); CHECK(m.alarms()==0); }},
        {"hot condition qualifies at delay", [] { Monitor m(limits()); feed(m,0,10); feed(m,999,10); CHECK(m.alarms()==0); feed(m,1000,10); CHECK(m.alarms()==TemperatureHigh); }},
        {"cold condition qualifies", [] { Monitor m(limits()); feed(m,0,-1); feed(m,1000,-1); CHECK(m.alarms()==TemperatureLow); }},
        {"low humidity qualifies", [] { Monitor m(limits()); feed(m,0,4,10); feed(m,1000,4,10); CHECK(m.alarms()==HumidityLow); }},
        {"multiple alarms coexist", [] { Monitor m(limits()); feed(m,0,10,98); feed(m,1000,10,98); CHECK(m.alarms()==(TemperatureHigh|HumidityHigh)); }},
        {"hysteresis prevents early clear", [] { Monitor m(limits()); feed(m,0,10); feed(m,1000,10); feed(m,2000,7.8F); feed(m,3000,7.8F); CHECK(m.alarms()==TemperatureHigh); }},
        {"recovery must persist", [] { Monitor m(limits()); feed(m,0,10); feed(m,1000,10); feed(m,2000,7); feed(m,2499,7); CHECK(m.alarms()!=0); feed(m,2500,7); CHECK(m.alarms()==0); }},
        {"recovery interrupted restarts timer", [] { Monitor m(limits()); feed(m,0,10); feed(m,1000,10); feed(m,2000,7); feed(m,2300,8); feed(m,2400,7); feed(m,2800,7); CHECK(m.alarms()!=0); feed(m,2900,7); CHECK(m.alarms()==0); }},
        {"invalid temperature faults immediately", [] { Monitor m(limits()); feed(m,0,NAN); CHECK(m.status()==Status::SensorFault); }},
        {"invalid RH range faults immediately", [] { Monitor m(limits()); feed(m,0,4,101); CHECK(m.status()==Status::SensorFault); }},
        {"sensor validity flag is respected", [] { Monitor m(limits()); auto s=sample(0); s.humidityRh.valid=false; m.ingest(s); m.tick(0); CHECK(m.status()==Status::SensorFault); }},
        {"missing optional sensors do not mask valid environment", [] { Monitor m(limits()); feed(m,0); CHECK(m.status()==Status::Monitoring); }},
        {"stale timeout boundary", [] { Monitor m(limits()); feed(m,0); m.tick(5000); CHECK(m.status()==Status::Monitoring); m.tick(5001); CHECK(m.status()==Status::SensorFault); }},
        {"new sample recovers stale data", [] { Monitor m(limits()); feed(m,0); m.tick(5001); feed(m,6000); CHECK(m.status()==Status::Monitoring); }},
        {"sensor fault retains active alarm", [] { Monitor m(limits()); feed(m,0,10); feed(m,1000,10); feed(m,2000,NAN); CHECK(m.status()==Status::SensorFault); CHECK(m.alarms()==TemperatureHigh); feed(m,3000,7); CHECK(m.alarms()==TemperatureHigh); feed(m,3500,7); CHECK(m.alarms()==0); }},
        {"sensor fault cancels incomplete qualification", [] { Monitor m(limits()); feed(m,0,10); feed(m,800,NAN); feed(m,900,10); feed(m,1200,10); CHECK(m.alarms()==0); feed(m,1900,10); CHECK(m.alarms()==TemperatureHigh); }},
        {"alarm qualification spans millis rollover", [] { Monitor m(limits()); const uint32_t start=0xFFFFFF00U; feed(m,start,10); feed(m,start+1000U,10); CHECK(m.alarms()==TemperatureHigh); }},
        {"sample age spans millis rollover", [] { Monitor m(limits()); feed(m,0xFFFFFF00U); m.tick(0x00000010U); CHECK(m.status()==Status::Monitoring); m.tick(0x00002000U); CHECK(m.status()==Status::SensorFault); }},
        {"button bounce ignored and held press emits once", [] { DebouncedButton b(30); CHECK(!b.update(true,0)); CHECK(!b.update(false,10)); CHECK(!b.update(true,20)); CHECK(!b.update(true,49)); CHECK(b.update(true,50)); CHECK(!b.update(true,500)); CHECK(!b.update(false,600)); CHECK(!b.update(false,630)); CHECK(!b.update(true,700)); CHECK(b.update(true,730)); }},
        {"button timer spans rollover", [] { DebouncedButton b(30); CHECK(!b.update(true,0xFFFFFFF0U)); CHECK(b.update(true,0x0000000EU)); }},
        {"invalid values serialize as null", [] { Monitor m(limits()); auto s=sample(0,NAN); s.batteryV={INFINITY,true}; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"temperature_c\":null")); CHECK(std::strstr(out,"\"battery_v\":null")); CHECK(!std::strstr(out,"nan")); CHECK(!std::strstr(out,"inf")); }},
        {"short output buffer fails closed", [] { Monitor m(limits()); feed(m,0); char out[12]; CHECK(!writeTelemetry(m,0,out,sizeof(out))); CHECK(out[0]=='\0'); CHECK(!writeTelemetry(m,0,nullptr,0)); }},
        {"unqualified gas is not published as a measurement", [] { Monitor m(limits()); auto s=sample(0); s.gasState=GasState::Warming; s.gasValid=true; s.gasAdc=200; m.ingest(s); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"raw_adc\":null")); }},
        {"demo is labelled and never claims food safety", [] { Monitor m(limits()); m.ingest(simulatedSample(0,1)); m.tick(0); char out[1024]; CHECK(writeTelemetry(m,0,out,sizeof(out))); CHECK(std::strstr(out,"\"simulated\":true")); CHECK(std::strstr(out,"\"food_safety_verified\":false")); }},
        {"zero delay supported for bench experiments", [] { auto l=limits(); l.assertAfterMs=0; l.recoverAfterMs=0; Monitor m(l); feed(m,0,10); CHECK(m.alarms()==TemperatureHigh); feed(m,1,4); CHECK(m.alarms()==0); }},
        {"warmup requires start and full interval", [] { WarmupGate g(1000); CHECK(!g.ready(5000)); g.start(6000); CHECK(!g.ready(6999)); CHECK(g.ready(7000)); }},
        {"warmup completion survives timer rollover", [] { WarmupGate g(1000); g.start(0); CHECK(g.ready(1000)); CHECK(g.ready(0xFFFFFFF0U)); CHECK(g.ready(10)); }},
        {"warmup restart clears qualification", [] { WarmupGate g(1000); g.start(0xFFFFFF00U); CHECK(g.ready(744)); g.start(900); CHECK(!g.ready(1000)); CHECK(g.ready(1900)); }}
    };
    size_t failures=0;
    for (const auto& test : tests) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
    }
    std::cout << tests.size()-failures << '/' << tests.size() << " tests passed\n";
    return failures ? 1 : 0;
}
