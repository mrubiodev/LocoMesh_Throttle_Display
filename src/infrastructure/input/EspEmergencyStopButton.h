#pragma once

#include <Arduino.h>
#include "../../core/IEmergencyStopButton.h"

// ============================================================================
// EspEmergencyStopButton
//
// La ISR SOLO pone una bandera volatile a true -- nada de Serial, nada de
// UDP, nada que toque el stack de red. Llamar a
// ICommandStationClient::emergencyStopAll() (que manda un paquete UDP)
// directamente desde una interrupcion en ESP8266 es terreno inestable: el
// stack de WiFi/lwIP no es reentrante de forma segura desde un contexto
// de ISR. Por eso el patron es "ISR pone bandera, loop() la consume ya
// mismo": consumeTriggered() se llama al PRINCIPIO de loop() (ver
// main.cpp), antes de tocar touch/encoder/lo que sea, asi que en la
// practica la latencia es "hasta la siguiente vuelta del bucle
// principal" (submilisegundos en el caso normal), no "hasta que el
// usuario navegue hasta la pantalla correcta" -- que es lo que importa
// de verdad aqui, aunque tecnicamente no sea la propia ISR quien dispara
// el stop como en el proyecto hermano Z21-Mega-GateWay (alli si es
// seguro hacerlo directamente desde la ISR, al no compartir stack con
// una pila de red por interrupcion).
//
// SOLO SOPORTA UNA INSTANCIA, mismo motivo y mismo patron que
// EspRotaryEncoderInput (attachInterrupt exige un puntero a funcion sin
// captura).
// ============================================================================
class EspEmergencyStopButton : public IEmergencyStopButton {
public:
    explicit EspEmergencyStopButton(uint8_t pin) : pin_(pin) {}

    bool begin() override {
        pinMode(pin_, INPUT_PULLUP);
        instance_ = this;
        attachInterrupt(digitalPinToInterrupt(pin_), isr, FALLING);
        return true;
    }

    bool consumeTriggered() override {
        // Igual que EspRotaryEncoderInput::read(): leer+resetear la
        // bandera debe ser atomico frente a que la ISR salte justo a
        // mitad, de ahi noInterrupts()/interrupts() (ventana minima, una
        // comparacion y una asignacion).
        noInterrupts();
        bool wasTriggered = triggered_;
        triggered_ = false;
        interrupts();
        return wasTriggered;
    }

private:
    static void IRAM_ATTR isr() {
        if (instance_) instance_->triggered_ = true;
    }

    uint8_t pin_;
    volatile bool triggered_ = false;

    // 'inline' (C++17): evita una definicion fuera de linea en un .cpp
    // aparte solo para esto, ver mismo patron/motivo en
    // EspRotaryEncoderInput::instance_.
    static inline EspEmergencyStopButton* instance_ = nullptr;
};
