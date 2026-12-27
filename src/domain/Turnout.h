#pragma once

#include <Arduino.h>
#include "Direction.h"

// ============================================================================
// Turnout
//
// Entidad de dominio pura que representa un desvio DCC (decoder de accesorio).
// La "direccion" aqui es la direccion de accesorio DCC (0-2047 en NMRA),
// no confundir con Direction (marcha de loco).
// ============================================================================
class Turnout {
public:
    Turnout(uint16_t address = 1, String label = "")
        : address_(address), label_(label), state_(TurnoutState::Straight) {}

    uint16_t address() const { return address_; }
    const String& label() const { return label_; }

    TurnoutState state() const { return state_; }
    void setState(TurnoutState state) { state_ = state; }
    void toggle() {
        state_ = (state_ == TurnoutState::Straight) ? TurnoutState::Diverging
                                                      : TurnoutState::Straight;
    }

private:
    uint16_t address_;
    String label_;
    TurnoutState state_;
};
