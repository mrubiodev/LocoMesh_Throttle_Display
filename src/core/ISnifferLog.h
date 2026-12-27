#pragma once

#include <Arduino.h>
#include "IPacketSniffer.h" // PacketDirection

// ============================================================================
// SniffedPacket
//
// Copia de un paquete capturado, lista para mostrar. Trunca a
// kMaxCapturedBytes: el sniffer es para depurar (ver que comando es y a
// que direccion), no para reconstruir paquetes byte a byte -- los
// paquetes Z21 que maneja este cliente rara vez superan esa longitud
// (Z21Protocol::kMaxPacketSize), y cuando lo hacen (LOCO_INFO con muchas
// funciones) los bytes que faltan son los menos interesantes para
// depurar (F13-F28 tras el XHeader/direccion/velocidad).
// ============================================================================
struct SniffedPacket {
    static constexpr uint8_t kMaxCapturedBytes = 20;

    unsigned long timestampMs = 0;
    PacketDirection direction = PacketDirection::Sent;
    uint8_t length = 0;      // longitud REAL del paquete (puede superar kMaxCapturedBytes)
    uint8_t data[kMaxCapturedBytes] = {};
};

// ============================================================================
// ISnifferLog (puerto de LECTURA + CONTROL)
//
// Quien quiere MOSTRAR el historial (EspWebPanel::handleSniffer) lee aqui.
// Ver comentario de IPacketSniffer.h sobre por que esta separado del
// puerto de escritura.
//
// isEnabled()/setEnabled() viven en ESTE puerto (no en IPacketSniffer)
// porque activar/desactivar la captura es una decision de quien MUESTRA
// y CONTROLA el sniffer (EspWebPanel, via /sniffer/toggle), no de quien
// solo genera paquetes (Z21Client): Z21Client sigue llamando a
// record() sin condicion, ajeno a si esta habilitado -- es la propia
// implementacion (ver RingBufferPacketSniffer) quien decide descartar la
// escritura cuando esta desactivado. Por defecto DESACTIVADO: capturar
// trafico Z21 no aporta nada el 99% del tiempo y solo se quiere encender
// puntualmente para depurar.
// ============================================================================
class ISnifferLog {
public:
    virtual ~ISnifferLog() = default;

    // Cuantas entradas hay disponibles ahora mismo (0..capacidad).
    virtual uint8_t count() const = 0;

    // Entrada en la posicion 'index' (0 = la mas reciente, count()-1 = la
    // mas antigua todavia en el buffer). 'index' fuera de rango devuelve
    // un SniffedPacket{} vacio (longitud 0), nunca lanza ni hace assert:
    // el llamador tipico es un bucle 0..count()-1, no hay forma de pasarse
    // salvo un error de programacion, y preferimos un dato vacio antes que
    // tumbar el ESP en una pantalla de diagnostico.
    virtual SniffedPacket at(uint8_t index) const = 0;

    // true si el sniffer esta capturando trafico ahora mismo. Arranca en
    // false (ver contrato de la implementacion): hay que activarlo
    // explicitamente desde /sniffer.
    virtual bool isEnabled() const = 0;

    // Activa/desactiva la captura. Desactivar NO borra lo ya capturado
    // (sigue disponible via count()/at() hasta que se sobreescriba o el
    // dispositivo reinicie) -- solo deja de anadir entradas nuevas.
    virtual void setEnabled(bool enabled) = 0;
};
