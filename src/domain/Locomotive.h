#pragma once

#include <Arduino.h>
#include "Direction.h"

// ============================================================================
// Locomotive
//
// Entidad de dominio pura: no sabe nada de Z21, UDP ni pantallas (SRP).
// Representa el estado local conocido de una locomotora DCC.
// La velocidad se modela en pasos 0-126 (formato de 128 velocidades de DCC),
// que es el mismo rango que usa LAN_X_SET_LOCO_DRIVE con dbSize=1 (128 pasos).
// ============================================================================
class Locomotive {
public:
    static constexpr uint8_t kMaxSpeedSteps = 126;
    static constexpr uint8_t kFunctionCount = 29; // F0..F28

    explicit Locomotive(uint16_t address = 3)
        : address_(address), speedStep_(0), direction_(Direction::Forward) {
        for (uint8_t i = 0; i < kFunctionCount; ++i) {
            functions_[i] = false;
        }
    }

    uint16_t address() const { return address_; }
    void setAddress(uint16_t address) { address_ = address; }

    uint8_t speedStep() const { return speedStep_; }
    void setSpeedStep(uint8_t step) {
        speedStep_ = step > kMaxSpeedSteps ? kMaxSpeedSteps : step;
    }

    Direction direction() const { return direction_; }
    void setDirection(Direction direction) { direction_ = direction; }
    void toggleDirection() {
        direction_ = (direction_ == Direction::Forward) ? Direction::Reverse
                                                          : Direction::Forward;
    }

    bool function(uint8_t index) const {
        return (index < kFunctionCount) ? functions_[index] : false;
    }
    void setFunction(uint8_t index, bool on) {
        if (index < kFunctionCount) {
            functions_[index] = on;
        }
    }
    void toggleFunction(uint8_t index) {
        if (index < kFunctionCount) {
            functions_[index] = !functions_[index];
        }
    }

    void emergencyStop() { speedStep_ = 0; }

private:
    uint16_t address_;
    uint8_t speedStep_;
    Direction direction_;
    bool functions_[kFunctionCount];
};
