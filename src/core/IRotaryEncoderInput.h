#pragma once

#include <Arduino.h>

// ============================================================================
// EncoderState
//
// Snapshot de lo ocurrido en el encoder DESDE LA ULTIMA LLAMADA a
// IRotaryEncoderInput::read(), no un estado absoluto -- mismo criterio que
// TouchPoint::pressed (evento de ESTE ciclo, no "esta pulsado ahora
// mismo"). steps=0 y buttonPressed=false es el caso normal (nada paso
// desde la ultima lectura).
// ============================================================================
struct EncoderState {
    // Detentes girados desde la ultima lectura: positivo = sentido
    // horario, negativo = antihorario, 0 = no giro. Puede ser >1 en
    // magnitud si el bucle principal tarda en llamar a read() y el
    // usuario gira varios clics de golpe (no se pierden pasos).
    int16_t steps = 0;

    // true SOLO en el ciclo en que se detecta una pulsacion NUEVA
    // (flanco de bajada, ya debounced). No indica "boton mantenido
    // pulsado": para eso el llamador tendria que rastrear su propio
    // estado ciclo a ciclo, y ningun consumidor actual (ThrottleScreen)
    // lo necesita todavia (YAGNI).
    bool buttonPressed = false;
};

// ============================================================================
// IRotaryEncoderInput (puerto)
//
// Abstrae la lectura de un encoder rotativo incremental con pulsador
// (tipo KY-040): quien consume esto (ScreenManager -> IScreen) no conoce
// GPIOs, interrupciones ni debounce, igual que ITouchInput para el touch
// resistivo. read() se llama una vez por iteracion de loop() (ver
// main.cpp), igual que ITouchInput::read().
//
// Implementacion concreta actual: infrastructure/input/EspRotaryEncoderInput
// ============================================================================
class IRotaryEncoderInput {
public:
    virtual ~IRotaryEncoderInput() = default;

    virtual bool begin() = 0;

    // Consume y devuelve lo acumulado desde la ultima llamada (steps se
    // resetea a 0 y buttonPressed a false tras cada read(), como un
    // "flush" -- si nadie llama a read() en un ciclo, lo girado ese
    // ciclo se acumula para el siguiente, ver EncoderState::steps).
    virtual EncoderState read() = 0;
};
