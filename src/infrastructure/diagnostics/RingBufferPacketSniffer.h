#pragma once

#include <Arduino.h>
#include "../../core/IPacketSniffer.h"
#include "../../core/ISnifferLog.h"

// ============================================================================
// RingBufferPacketSniffer
//
// Unica implementacion de IPacketSniffer/ISnifferLog: buffer circular en
// RAM de tamano fijo (kCapacity), sin asignacion dinamica (nada de
// String/std::vector aqui, memoria reservada de una vez como miembro).
// Pensado para caber comodamente en el ESP8266 junto al resto del
// proyecto: kCapacity=24 * sizeof(SniffedPacket)(~28 bytes) ~= 670 bytes.
//
// record() (escritura, IPacketSniffer) se llama desde Z21Client en su hot
// path -- O(1), sin bloquear. at()/count() (lectura, ISnifferLog) los usa
// EspWebPanel al render izar /sniffer, con la request HTTP ya en curso
// -- tambien O(1) por entrada, para no alargar esa respuesta.
//
// Implementa AMBAS interfaces en la misma clase (un unico buffer, dos
// roles) en vez de dos clases separadas: no hay estado que sincronizar
// entre "el que escribe" y "el que lee" porque son el mismo objeto -- si
// se separara en dos clases habria que decidir cual posee el buffer y
// como la otra le apunta, complejidad extra sin beneficio real aqui (las
// dos interfaces siguen separadas para quien las CONSUME, que es lo que
// importa para ISP: Z21Client nunca ve count()/at(), EspWebPanel nunca ve
// record()).
// ============================================================================
class RingBufferPacketSniffer : public IPacketSniffer, public ISnifferLog {
public:
    static constexpr uint8_t kCapacity = 24;

    void record(PacketDirection direction, const uint8_t* data,
                uint8_t length) override {
        // Desactivado por defecto (enabled_ = false, ver ISnifferLog): si
        // nadie lo ha activado desde /sniffer, descartar sin tocar el
        // buffer ni writeIndex_/storedCount_ -- record() sigue siendo
        // O(1) en cualquier caso (Z21Client no nota la diferencia).
        if (!enabled_) return;

        SniffedPacket& slot = buffer_[writeIndex_];
        slot.timestampMs = millis();
        slot.direction = direction;
        slot.length = length;
        uint8_t toCopy = length < SniffedPacket::kMaxCapturedBytes
                              ? length
                              : SniffedPacket::kMaxCapturedBytes;
        memcpy(slot.data, data, toCopy);

        writeIndex_ = static_cast<uint8_t>((writeIndex_ + 1) % kCapacity);
        if (storedCount_ < kCapacity) {
            ++storedCount_;
        }
    }

    uint8_t count() const override { return storedCount_; }

    SniffedPacket at(uint8_t index) const override {
        if (index >= storedCount_) {
            return SniffedPacket{}; // fuera de rango: vacio, ver contrato en ISnifferLog
        }
        // index=0 debe ser la escritura MAS RECIENTE, es decir la anterior
        // a writeIndex_; index=count()-1 la mas antigua todavia guardada.
        uint8_t offset = static_cast<uint8_t>(index + 1);
        uint8_t slot = static_cast<uint8_t>((writeIndex_ + kCapacity - offset) % kCapacity);
        return buffer_[slot];
    }

    bool isEnabled() const override { return enabled_; }
    void setEnabled(bool enabled) override { enabled_ = enabled; }

private:
    SniffedPacket buffer_[kCapacity];
    uint8_t writeIndex_ = 0;   // proxima posicion a escribir
    uint8_t storedCount_ = 0;  // cuantas entradas validas hay (satura en kCapacity)
    bool enabled_ = false;     // desactivado por defecto, ver record() y ISnifferLog
};
