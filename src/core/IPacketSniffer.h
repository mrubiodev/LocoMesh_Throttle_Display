#pragma once

#include <Arduino.h>

// ============================================================================
// PacketDirection
//
// Sentido de un paquete Z21 capturado por el sniffer: Sent = lo mando este
// cliente: Received = lo recibio de la central (respuesta o broadcast).
// ============================================================================
enum class PacketDirection : uint8_t { Sent, Received };

// ============================================================================
// IPacketSniffer (puerto de ESCRITURA)
//
// Quien genera/recibe paquetes crudos (Z21Client) registra aqui cada uno,
// sin saber que hay detras -- un buffer en RAM, un log a Serial, nada
// (implementacion nula en tests). Deliberadamente separado de ISnifferLog
// (puerto de LECTURA, ver ese header): Z21Client solo escribe, nunca lee;
// quien muestra el historial (EspWebPanel) solo lee, nunca escribe (ISP).
//
// record() se llama desde el hot path de Z21Client::poll()/send() en cada
// paquete: la implementacion debe ser O(1) y no bloquear (nada de I/O
// sincrono aqui), para no introducir jitter en el resto del proyecto.
// ============================================================================
class IPacketSniffer {
public:
    virtual ~IPacketSniffer() = default;
    virtual void record(PacketDirection direction, const uint8_t* data,
                         uint8_t length) = 0;
};
