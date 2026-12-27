#pragma once

// ============================================================================
// IEmergencyStopButton (puerto)
//
// Abstrae la seta de parada de emergencia fisica (ver PIN_ESTOP en
// PinConfig.h) -- DISTINTA del pulsador del encoder (IRotaryEncoderInput),
// que ya dispara su propio E-stop de la loco activa desde
// ThrottleScreen::onEncoderButton(). Esta es la version "parar todo, ya":
// quien la consuma (main.cpp) debe llamar a
// ICommandStationClient::emergencyStopAll(), no solo a la loco actual.
//
// A diferencia de ITouchInput/IRotaryEncoderInput, esto NO pasa por
// ScreenManager/IScreen: se consulta directamente en el loop principal,
// antes que nada mas, para no depender de que pantalla este activa ni de
// ningun retardo de esa capa (ver comentario de consumeTriggered()).
//
// Implementacion concreta actual: infrastructure/input/EspEmergencyStopButton
// ============================================================================
class IEmergencyStopButton {
public:
    virtual ~IEmergencyStopButton() = default;

    virtual bool begin() = 0;

    // true SOLO la primera vez que se llama tras detectarse la pulsacion
    // (consume el evento: la siguiente llamada vuelve a dar false hasta
    // la proxima pulsacion). No hay debounce ni deteccion de flanco fino
    // como en IRotaryEncoderInput::read() -- no hace falta: la seta es
    // una parada, no una entrada continua, y da igual si el rebote
    // mecanico del contacto dispara esto "varias veces": el efecto de
    // llamar a emergencyStopAll() dos veces seguidas es el mismo que
    // llamarlo una.
    virtual bool consumeTriggered() = 0;
};
