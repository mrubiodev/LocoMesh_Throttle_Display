#pragma once

#include <Arduino.h>

// ============================================================================
// IUdpTransport (puerto)
//
// Abstrae el envio/recepcion UDP. Permite que Z21Client no dependa
// directamente de WiFiUDP (clase concreta del framework Arduino), sino de
// esta interfaz -> facilita tests unitarios con un transporte simulado
// (mock) que no requiere hardware WiFi real.
// ============================================================================
class IUdpTransport {
public:
    virtual ~IUdpTransport() = default;

    virtual bool begin(uint16_t localPort) = 0;
    virtual bool sendPacket(const uint8_t* data, size_t length,
                             const char* hostIp, uint16_t hostPort) = 0;

    // Devuelve el numero de bytes disponibles para leer (0 si no hay nada).
    virtual int parsePacket() = 0;
    // Lee hasta 'maxLength' bytes del paquete ya parseado. Devuelve bytes leidos.
    virtual int readPacket(uint8_t* buffer, size_t maxLength) = 0;
};
