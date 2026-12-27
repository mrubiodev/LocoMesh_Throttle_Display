#pragma once

#include "../core/IScreen.h"
#include "../core/ITouchInput.h"
#include "../core/IRotaryEncoderInput.h"

// ============================================================================
// ScreenManager
//
// Mantiene la pantalla activa y le reenvia los eventos de touch/encoder/
// update. Anadir una pantalla nueva (p.ej. TurnoutScreen) NO requiere
// modificar esta clase: solo se instancia y se llama a switchTo()
// (Open/Closed).
// ============================================================================
class ScreenManager {
public:
    ScreenManager() : current_(nullptr) {}

    void switchTo(IScreen& screen) {
        current_ = &screen;
        current_->onEnter();
    }

    void update() {
        if (current_) {
            current_->update();
        }
    }

    void handleTouch(const TouchPoint& point) {
        if (current_ && point.pressed) {
            current_->onTouch(point);
        }
    }

    // Reenvia lo acumulado por el encoder desde la ultima lectura a la
    // pantalla activa. Se separa giro/boton en dos llamadas (en vez de
    // pasar el EncoderState entero) para que IScreen no dependa de
    // EncoderState como tipo -- mismo criterio que TouchPoint se
    // desestructura en filtros (point.pressed) antes de llegar a
    // onTouch, no al reves.
    void handleEncoder(const EncoderState& state) {
        if (!current_) return;
        if (state.steps != 0) {
            current_->onEncoderRotate(state.steps);
        }
        if (state.buttonPressed) {
            current_->onEncoderButton();
        }
    }

    IScreen* current() const { return current_; }

private:
    IScreen* current_;
};
