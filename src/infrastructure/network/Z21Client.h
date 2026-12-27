#pragma once

#include <Arduino.h>
#include "../../core/ICommandStationClient.h"
#include "../../core/IUdpTransport.h"
#include "../../core/IPacketSniffer.h"
#include "Z21Protocol.h"

// ============================================================================
// Z21Client
//
// Implementacion concreta de ICommandStationClient para el protocolo LAN Z21.
// Depende de IUdpTransport (abstraccion), no de WiFiUDP directamente ->
// Dependency Inversion Principle: se puede sustituir el transporte real por
// uno simulado en tests sin tocar esta clase.
// ============================================================================
class Z21Client : public ICommandStationClient {
public:
    Z21Client(IUdpTransport& transport, const char* hostIp, uint16_t hostPort,
               uint16_t localPort)
        : transport_(transport),
          hostIp_(hostIp),
          hostPort_(hostPort),
          localPort_(localPort),
          connected_(false),
          lastKeepAliveMs_(0),
          pendingTurnoutDeactivateAt_(0),
          hasPendingTurnoutDeactivate_(false) {}

    bool begin() override {
        connected_ = transport_.begin(localPort_);
        if (connected_) {
            sendSetBroadcastFlags(0x00000001); // cambios basicos de loco/sistema
        }
        return connected_;
    }

    void poll() override {
        int size = transport_.parsePacket();
        if (size > 0) {
            uint8_t buffer[kMaxDatagramSize];
            int read = transport_.readPacket(buffer, sizeof(buffer));
            if (read == size && read > 0 && static_cast<size_t>(read) <= sizeof(buffer)) {
                size_t offset = 0;
                while (offset + 4 <= static_cast<size_t>(read)) {
                    size_t frameLength = buffer[offset] | (static_cast<size_t>(buffer[offset + 1]) << 8);
                    if (frameLength < 4 || frameLength > static_cast<size_t>(read) - offset) break;
                    if (sniffer_) sniffer_->record(PacketDirection::Received, buffer + offset, static_cast<uint8_t>(frameLength));
                    handleIncomingPacket(buffer + offset, frameLength);
                    offset += frameLength;
                }
            }
        }

        uint32_t now = millis();
        if (now - lastKeepAliveMs_ > kKeepAliveIntervalMs) {
            sendSetBroadcastFlags(0x00000001);
            lastKeepAliveMs_ = now;
        }

        // Segunda mitad de la secuencia Activate/Deactivate de un desvio
        // (ver Z21Protocol::buildSetTurnout). No bloqueante: se resuelve
        // aqui, en el siguiente poll() tras cumplirse el plazo.
        if (hasPendingTurnoutDeactivate_ && static_cast<int32_t>(now - pendingTurnoutDeactivateAt_) >= 0) {
            if (releasePendingTurnout()) {
                hasPendingTurnoutDeactivate_ = false;
            } else {
                pendingTurnoutDeactivateAt_ = now + kTurnoutActivateMs;
            }
        }
    }

    bool isConnected() const override { return connected_; }

    void setLocoSpeed(uint16_t locoAddress, uint8_t speedStep,
                       Direction direction) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetLocoDrive(packet, locoAddress,
                                                      speedStep, direction);
        send(packet, len);
    }

    void setLocoFunction(uint16_t locoAddress, uint8_t functionIndex,
                          bool on) override {
        if (functionIndex >= LocoInfo::kFunctionCount) return;
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetLocoFunction(packet, locoAddress,
                                                          functionIndex, on);
        send(packet, len);
    }

    void emergencyStopLoco(uint16_t locoAddress, Direction direction = Direction::Forward) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildEmergencyStopLoco(packet, locoAddress, direction);
        send(packet, len);
    }

    void requestLocoInfo(uint16_t locoAddress) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildGetLocoInfo(packet, locoAddress);
        send(packet, len);
    }

    void setLocoInfoCallback(LocoInfoCallback callback) override {
        locoInfoCallback_ = callback;
    }

    void setTurnoutInfoCallback(TurnoutInfoCallback callback) override {
        turnoutInfoCallback_ = callback;
    }

    void setExtAccessory(uint16_t rawAddress, uint8_t aspectValue) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetExtAccessory(packet, rawAddress, aspectValue);
        send(packet, len);
    }

    void requestExtAccessoryInfo(uint16_t rawAddress) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildGetExtAccessoryInfo(packet, rawAddress);
        send(packet, len);
    }

    void setExtAccessoryInfoCallback(ExtAccessoryInfoCallback callback) override {
        extAccessoryInfoCallback_ = callback;
    }

    void setTrackPowerCallback(TrackPowerCallback callback) override {
        trackPowerCallback_ = callback;
    }

    void setEmergencyStoppedCallback(EmergencyStoppedCallback callback) override {
        emergencyStoppedCallback_ = callback;
    }

    void setTurnout(uint16_t turnoutAddress, bool diverging) override {
        // Secuencia recomendada por la spec (Q=0): Activate ahora,
        // Deactivate ~150ms despues. Ver docs/02-protocolo-z21.md.
        // Never overwrite an outstanding pulse. Identical repeated requests
        // do not extend it; a new request must first release the preceding output.
        if (hasPendingTurnoutDeactivate_) {
            if (pendingTurnoutAddress_ == turnoutAddress && pendingTurnoutDiverging_ == diverging && pendingTurnoutHost_ == hostIp_ && pendingTurnoutPort_ == hostPort_) return;
            if (!releasePendingTurnout()) return;
            hasPendingTurnoutDeactivate_ = false;
        }
        if (!sendTurnoutPacket(turnoutAddress, diverging, /*activate=*/true)) return;

        pendingTurnoutHost_ = hostIp_;
        pendingTurnoutPort_ = hostPort_;
        pendingTurnoutAddress_ = turnoutAddress;
        pendingTurnoutDiverging_ = diverging;
        pendingTurnoutDeactivateAt_ = millis() + kTurnoutActivateMs;
        hasPendingTurnoutDeactivate_ = true;
    }

    void emergencyStopAll() override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildEmergencyStopAll(packet);
        send(packet, len);
    }

    void setTrackPower(bool on) override {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetTrackPower(packet, on);
        send(packet, len);
    }

    void setHost(const String& ip, uint16_t port) override {
        hostIp_ = ip;
        hostPort_ = port;
    }

    String hostIp() const override { return hostIp_; }
    uint16_t hostPort() const override { return hostPort_; }

private:
    static constexpr size_t kMaxDatagramSize = 128;
    static constexpr uint32_t kKeepAliveIntervalMs = 30000;
    static constexpr uint32_t kTurnoutActivateMs = 150;

    void sendSetBroadcastFlags(uint32_t flags) {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetBroadcastFlags(packet, flags);
        send(packet, len);
    }

    bool sendTurnoutPacket(uint16_t address, bool diverging, bool activate) {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetTurnout(packet, address, diverging,
                                                     activate);
        return send(packet, len);
    }

    bool releasePendingTurnout() {
        uint8_t packet[Z21Protocol::kMaxPacketSize];
        size_t len = Z21Protocol::buildSetTurnout(packet, pendingTurnoutAddress_, pendingTurnoutDiverging_, false);
        if (sniffer_) sniffer_->record(PacketDirection::Sent, packet, static_cast<uint8_t>(len));
        return transport_.sendPacket(packet, len, pendingTurnoutHost_.c_str(), pendingTurnoutPort_);
    }

    void handleIncomingPacket(const uint8_t* buffer, size_t length) {
        LocoInfo locoInfo;
        if (Z21Protocol::tryParseLocoInfo(buffer, length, locoInfo)) {
            if (locoInfoCallback_) {
                locoInfoCallback_(locoInfo);
            }
            return;
        }

        TurnoutInfo turnoutInfo;
        if (Z21Protocol::tryParseTurnoutInfo(buffer, length, turnoutInfo)) {
            if (turnoutInfoCallback_) {
                turnoutInfoCallback_(turnoutInfo);
            }
            return;
        }

        ExtAccessoryInfo extAccessoryInfo;
        if (Z21Protocol::tryParseExtAccessoryInfo(buffer, length, extAccessoryInfo)) {
            if (extAccessoryInfoCallback_) {
                extAccessoryInfoCallback_(extAccessoryInfo);
            }
            return;
        }

        bool trackPowerOn;
        if (Z21Protocol::tryParseTrackPower(buffer, length, trackPowerOn)) {
            if (trackPowerCallback_) {
                trackPowerCallback_(trackPowerOn);
            }
            return;
        }

        if (Z21Protocol::tryParseStopped(buffer, length)) {
            if (emergencyStoppedCallback_) {
                emergencyStoppedCallback_();
            }
            return;
        }

        // TODO: parsear LAN_SYSTEMSTATE_DATACHANGED (corto circuito, modo
        // programacion...) cuando el proyecto lo necesite. Requeriria ademas
        // pedir BCFLAG_SYSTEMSTATE (0x00000100) en SET_BROADCASTFLAGS, no
        // solo BCFLAG_BASIC como ahora. Ver docs/04-plan-de-desarrollo.md.
    }

    bool send(const uint8_t* data, size_t length) {
        if (sniffer_) {
            sniffer_->record(PacketDirection::Sent, data,
                              static_cast<uint8_t>(length));
        }
        return transport_.sendPacket(data, length, hostIp_.c_str(), hostPort_);
    }

public:
    // Enchufa un sniffer opcional (p.ej. RingBufferPacketSniffer, para que
    // EspWebPanel pueda mostrar el trafico Z21 reciente en /sniffer). NO
    // forma parte de ICommandStationClient: es un metodo propio de esta
    // implementacion concreta, no un contrato que toda central de comandos
    // deba cumplir (ISP) -- main.cpp, que ya conoce el tipo concreto
    // Z21Client, lo llama directamente sobre el objeto global.
    void setSniffer(IPacketSniffer& sniffer) { sniffer_ = &sniffer; }

private:
    IPacketSniffer* sniffer_ = nullptr;

    IUdpTransport& transport_;
    String hostIp_;
    uint16_t hostPort_;
    uint16_t localPort_;
    bool connected_;
    uint32_t lastKeepAliveMs_;

    LocoInfoCallback locoInfoCallback_;
    TurnoutInfoCallback turnoutInfoCallback_;
    ExtAccessoryInfoCallback extAccessoryInfoCallback_;
    TrackPowerCallback trackPowerCallback_;
    EmergencyStoppedCallback emergencyStoppedCallback_;

    String pendingTurnoutHost_;
    uint16_t pendingTurnoutPort_ = 0;
    uint16_t pendingTurnoutAddress_ = 0;
    bool pendingTurnoutDiverging_ = false;
    uint32_t pendingTurnoutDeactivateAt_;
    bool hasPendingTurnoutDeactivate_;
};
