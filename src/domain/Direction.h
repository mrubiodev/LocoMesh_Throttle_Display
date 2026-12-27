#pragma once

// Direccion de marcha de una locomotora.
enum class Direction : uint8_t {
    Reverse = 0,
    Forward = 1
};

// Estado de un desvio (posicion del cambio de agujas).
// Convencion DCC habitual: 0 = recto/normal (P0), 1 = desviado (P1).
enum class TurnoutState : uint8_t {
    Straight = 0,
    Diverging = 1
};
