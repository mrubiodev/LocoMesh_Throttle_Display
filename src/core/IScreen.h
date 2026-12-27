#pragma once

#include "ITouchInput.h"

// ============================================================================
// IScreen (puerto)
//
// Cada pantalla del throttle (seleccion de loco, control de velocidad,
// funciones, desvios...) implementa esta interfaz. El ScreenManager solo
// conoce IScreen: anadir una pantalla nueva NO requiere modificar el
// ScreenManager (Open/Closed Principle).
// ============================================================================
class IScreen {
public:
    virtual ~IScreen() = default;

    // Se llama una vez al entrar a la pantalla (p.ej. para pintar el fondo fijo).
    virtual void onEnter() = 0;

    // Se llama en cada iteracion del loop principal.
    virtual void update() = 0;

    // Se llama cuando hay un toque nuevo en la pantalla.
    virtual void onTouch(const TouchPoint& point) = 0;

    // Nombre identificativo, util para logging/depuracion.
    virtual const char* name() const = 0;

    // --- Encoder rotativo (opcional, ver IRotaryEncoderInput) ---
    //
    // UNICOS metodos NO puros de la interfaz, a proposito: cuando se
    // anadio el encoder, exigir que las 9 pantallas de entonces
    // implementaran soporte de golpe habria sido una rotura de
    // compilacion generalizada. El default no-op sigue aqui aunque HOY
    // todas las pantallas menos TouchCalibrationScreen ya tienen
    // implementacion propia (ver ui/EncoderMenu.h para las que son listas/
    // menus/teclados, y ThrottleScreen para control directo de valor) --
    // TouchCalibrationScreen se queda con el default a proposito (ver su
    // comentario de cabecera: calibra el touch a partir de coordenadas
    // reales, un sustituto por encoder no tiene sentido ahi). El default
    // sigue siendo el mecanismo correcto para pantallas nuevas que no
    // necesiten encoder (Open/Closed: se puede anadir un IScreen sin
    // tener que pensar en esto).
    //
    // Se llama cuando el encoder gira desde la ultima lectura (ver
    // EncoderState::steps): positivo = horario, negativo = antihorario.
    virtual void onEncoderRotate(int16_t steps) { (void)steps; }

    // Se llama en el flanco de pulsacion del boton del encoder (ya
    // debounced, ver EncoderState::buttonPressed).
    virtual void onEncoderButton() {}
};
