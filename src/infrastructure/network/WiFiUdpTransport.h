#pragma once

#include <WiFiUdp.h>
#include "../../core/IUdpTransport.h"

// ============================================================================
// WiFiUdpTransport
//
// Unica clase del proyecto que toca WiFiUDP directamente. Todo lo demas
// (Z21Client, Z21Protocol) trabaja contra la interfaz IUdpTransport.
// ============================================================================
class WiFiUdpTransport : public IUdpTransport {
public:
    bool begin(uint16_t localPort) override {
        return udp_.begin(localPort) == 1;
    }

    bool sendPacket(const uint8_t* data, size_t length, const char* hostIp,
                     uint16_t hostPort) override {
        IPAddress ip;
        if (!ip.fromString(hostIp)) {
            return false;
        }
        udp_.beginPacket(ip, hostPort);
        udp_.write(data, length);
        return udp_.endPacket() == 1;
    }

    int parsePacket() override { return udp_.parsePacket(); }

    int readPacket(uint8_t* buffer, size_t maxLength) override {
        return udp_.read(buffer, maxLength);
    }

private:
    WiFiUDP udp_;
};
