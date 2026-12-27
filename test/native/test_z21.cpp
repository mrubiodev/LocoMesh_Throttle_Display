#include <algorithm>
#include <iostream>
#include <vector>
#include "../../src/infrastructure/network/Z21Client.h"
static uint32_t nowMs = 0;
uint32_t millis() { return nowMs; }
static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::cerr << __LINE__ << ": " #x "\n"; } } while (0)
using Bytes = std::vector<uint8_t>;
Bytes frame(std::initializer_list<uint8_t> payload) {
    Bytes b{static_cast<uint8_t>(payload.size() + 5),0,0x40,0};
    uint8_t x = 0; for (auto v: payload) { b.push_back(v); x ^= v; }
    b.push_back(x); return b;
}
struct FakeUdp: IUdpTransport {
    struct Sent { Bytes bytes; String ip; uint16_t port; };
    std::vector<Sent> tx;
    Bytes rx;
    bool fail = false;
    bool begin(uint16_t) override { return true; }
    bool sendPacket(const uint8_t* d, size_t n, const char* ip, uint16_t port) override {
        tx.push_back({Bytes(d,d+n),ip,port}); return !fail;
    }
    int parsePacket() override { return static_cast<int>(rx.size()); }
    int readPacket(uint8_t* d,size_t n) override {
        size_t k = std::min(n,rx.size()); std::copy_n(rx.begin(),k,d); rx.clear(); return static_cast<int>(k);
    }
    bool active(size_t i) const { return (tx.at(i).bytes.at(7)&8)!=0; }
};
int main() {
    uint8_t bytes[32]{};
    Z21Protocol::buildSetLocoDrive(bytes,3,0,Direction::Reverse); CHECK(bytes[8]==0);
    Z21Protocol::buildSetLocoDrive(bytes,3,1,Direction::Forward); CHECK(bytes[8]==0x82);
    Z21Protocol::buildSetLocoDrive(bytes,3,126,Direction::Reverse); CHECK(bytes[8]==127);
    bool on=false;
    auto power=frame({0x61,0x01});
    CHECK(Z21Protocol::tryParseTrackPower(power.data(),power.size(),on)&&on);
    auto bad=power; bad[6]^=1; CHECK(!Z21Protocol::tryParseTrackPower(bad.data(),bad.size(),on));
    bad=power; bad[0]=6; CHECK(!Z21Protocol::tryParseTrackPower(bad.data(),bad.size(),on));
    bad=frame({0x61,0x08}); CHECK(!Z21Protocol::tryParseTrackPower(bad.data(),bad.size(),on));
    LocoInfo info;
    auto loco=frame({0xEF,0,3,4,0x81,0x11,1,2,4});
    CHECK(Z21Protocol::tryParseLocoInfo(loco.data(),loco.size(),info)&&info.speedStep==0&&info.direction==Direction::Forward&&info.functions[0]&&info.functions[1]&&info.functions[5]&&info.functions[14]&&info.functions[23]);
    loco=frame({0xEF,0,3,4,127}); CHECK(Z21Protocol::tryParseLocoInfo(loco.data(),loco.size(),info)&&info.speedStep==126);
    CHECK(!Z21Protocol::tryParseLocoInfo(loco.data(),loco.size()-1,info));
    auto stop=frame({0x81,0}); CHECK(Z21Protocol::tryParseStopped(stop.data(),stop.size()));
    bad=frame({0x81,1}); CHECK(!Z21Protocol::tryParseStopped(bad.data(),bad.size()));
    auto turnout=frame({0x43,0,3,2}); TurnoutInfo ti; CHECK(Z21Protocol::tryParseTurnoutInfo(turnout.data(),turnout.size(),ti)&&ti.known&&ti.state==TurnoutState::Diverging);
    auto ext=frame({0x44,0,9,5,0}); ExtAccessoryInfo ei; CHECK(Z21Protocol::tryParseExtAccessoryInfo(ext.data(),ext.size(),ei)&&ei.valid&&ei.aspectValue==5);
    FakeUdp udp; Z21Client c(udp,"192.0.2.1",21105,21106);
    CHECK(c.begin()); udp.tx.clear();
    int powers=0,stops=0;c.setTrackPowerCallback([&](bool){++powers;}); c.setEmergencyStoppedCallback([&](){++stops;});
    udp.rx=power; udp.rx.insert(udp.rx.end(),stop.begin(),stop.end()); c.poll(); CHECK(powers==1&&stops==1);
    udp.rx=power;udp.rx.resize(129);c.poll();CHECK(powers==1);
    c.emergencyStopLoco(3); CHECK(udp.tx.back().bytes[8]==0x81);udp.tx.clear();
    c.setLocoFunction(3,29,true); CHECK(udp.tx.empty());udp.tx.clear();
    nowMs=100;c.setTurnout(1,false);nowMs=120;c.setTurnout(1,false);CHECK(udp.tx.size()==1);
    nowMs=130;c.setTurnout(2,true);CHECK(udp.tx.size()==3); if(udp.tx.size()==3){CHECK(!udp.active(1)&&udp.tx[1].bytes[6]==1);CHECK(udp.active(2)&&udp.tx[2].bytes[6]==2);}
    nowMs=280;c.poll();CHECK(!udp.active(udp.tx.size()-1));
    udp.tx.clear();nowMs=0xFFFFFFC0;c.setTurnout(3,false);c.poll();CHECK(udp.active(0));
    const size_t preDeadline=udp.tx.size(); nowMs=0x55;c.poll();CHECK(udp.tx.size()==preDeadline);nowMs=0x56;c.poll();CHECK(udp.tx.size()==preDeadline+1&&!udp.active(udp.tx.size()-1));
    nowMs=1000;udp.tx.clear();c.setTurnout(4,true);c.setHost("192.0.2.2",21105);nowMs=1150;c.poll();CHECK(udp.tx.back().ip=="192.0.2.1"&&!udp.active(udp.tx.size()-1));
    nowMs=1200;udp.tx.clear();c.setTurnout(7,false);udp.fail=true;nowMs=1350;c.poll();c.setTurnout(8,true);CHECK(!udp.active(udp.tx.size()-1));udp.fail=false;c.setTurnout(8,true);CHECK(udp.active(udp.tx.size()-1)&&udp.tx.back().bytes[6]==8);
    std::cout << checks-failures << "/" << checks << " passed\n"; return failures?1:0;
}
