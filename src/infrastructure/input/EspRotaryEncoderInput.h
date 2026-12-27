#pragma once

#include <Arduino.h>
#include "../../core/IRotaryEncoderInput.h"

// ============================================================================
// EspRotaryEncoderInput
//
// Unica implementacion de IRotaryEncoderInput: decodificacion completa en
// cuadratura (4x) por interrupcion en AMBOS pines (CLK y DT), con la
// tabla de transicion de estados clasica (la misma logica que usa la
// libreria "Encoder" de Paul Stoffregen/PJRC) -- mas robusta frente a
// rebotes que el atajo mas comun en tutoriales ("leer DT en el flanco de
// CLK"), que con encoders baratos tipo KY-040 pierde o duplica pasos si
// hay rebote justo en ese flanco.
//
// SOLO SOPORTA UNA INSTANCIA: attachInterrupt() de la API Arduino/ESP8266
// exige un puntero a funcion sin estado capturado (nada de lambdas con
// captura ni std::function), asi que la ISR es una funcion static que
// accede a la unica instancia activa via instance_. Suficiente para este
// proyecto (un unico encoder fisico); soportar varios exigiria
// parametrizar la ISR con una tabla instancia<->pin, complejidad que no
// se justifica aqui (YAGNI, ver tambien el mismo criterio en
// RingBufferPacketSniffer sobre no partir en mas clases de las que hacen
// falta).
//
// handleInterrupt() es el hot path (se dispara en CADA flanco de CLK/DT,
// cientos de veces por segundo girando rapido): solo aritmetica de
// enteros sobre variables volatile, sin Serial ni ningun otro I/O, y
// marcada IRAM_ATTR (obligatorio en ESP8266: una ISR que no vive en
// IRAM provoca una excepcion en tiempo de ejecucion si el flash esta
// ocupado en ese instante, p.ej. sirviendo una pagina de EspWebPanel).
// ============================================================================
class EspRotaryEncoderInput : public IRotaryEncoderInput {
public:
    // stepsPerDetent: cuantas transiciones de cuadratura (de las 4 que
    // hay por "clic" mecanico en un KY-040 tipico) forman un detente
    // logico. 4 es el valor tipico para KY-040; algunos encoders (sobre
    // todo los de eje sin muescas, tipo volante) reportan 1 o 2 -- si el
    // giro se nota "flojo" (varios pasos por clic percibido) o "duro"
    // (hace falta girar mucho para 1 paso), es el primer valor a ajustar.
    EspRotaryEncoderInput(uint8_t pinClk, uint8_t pinDt, uint8_t pinButton,
                           uint8_t stepsPerDetent = 4)
        : pinClk_(pinClk), pinDt_(pinDt), pinButton_(pinButton),
          stepsPerDetent_(stepsPerDetent) {}

    bool begin() override {
        pinMode(pinClk_, INPUT_PULLUP);
        pinMode(pinDt_, INPUT_PULLUP);
        pinMode(pinButton_, INPUT_PULLUP);

        instance_ = this;
        state_ = readGrayState();
        attachInterrupt(digitalPinToInterrupt(pinClk_), isr, CHANGE);
        attachInterrupt(digitalPinToInterrupt(pinDt_), isr, CHANGE);
        return true;
    }

    EncoderState read() override {
        EncoderState out;

        // pulses_ la escribe la ISR en cualquier momento: leerla y
        // resetearla a la vez debe ser atomico frente a una interrupcion
        // a mitad de la operacion, de ahi noInterrupts()/interrupts().
        // Ventana minima (una resta, una asignacion) -- no introduce
        // jitter apreciable en el resto del firmware.
        noInterrupts();
        int32_t pulsesSinceLastRead = pulses_;
        pulses_ = 0;
        interrupts();

        // pendingPulses_ arrastra el resto que todavia no completa un
        // detente entero (p.ej. si stepsPerDetent_=4 y solo giraron 2
        // pulsos de cuadratura, steps=0 este ciclo pero esos 2 pulsos NO
        // se pierden: se suman al siguiente read()).
        pendingPulses_ += pulsesSinceLastRead;
        out.steps = static_cast<int16_t>(pendingPulses_ / stepsPerDetent_);
        pendingPulses_ %= stepsPerDetent_;

        out.buttonPressed = pollButton();
        return out;
    }

private:
    // Indice = (estado_anterior << 2) | estado_nuevo, cada estado 2 bits
    // (CLK<<1 | DT). +1 = paso horario, -1 = antihorario, 0 = transicion
    // que no deberia darse en una secuencia de Gray limpia (rebote o
    // flanco perdido): se ignora en vez de "adivinar" un sentido.
    static constexpr int8_t kTransitionTable[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0,
    };

    uint8_t readGrayState() const {
        return static_cast<uint8_t>((digitalRead(pinClk_) << 1) | digitalRead(pinDt_));
    }

    static void IRAM_ATTR isr() {
        if (instance_) instance_->handleInterrupt();
    }

    void IRAM_ATTR handleInterrupt() {
        uint8_t newState = readGrayState();
        uint8_t index = static_cast<uint8_t>((state_ << 2) | newState);
        pulses_ += kTransitionTable[index];
        state_ = newState;
    }

    // Debounce simple por tiempo: el pulsador NO tiene interrupcion
    // propia, se sondea aqui dentro de read() (llamado cada loop(),
    // igual que ITouchInput::read()) -- a diferencia del giro, que si
    // necesita ISR por la velocidad a la que puede llegar a rotar, un
    // boton pulsado a mano no necesita mas resolucion que "una vez por
    // iteracion del loop principal".
    bool pollButton() {
        bool down = digitalRead(pinButton_) == LOW; // INPUT_PULLUP: LOW = pulsado
        unsigned long now = millis();
        bool pressedEdge = false;
        if (down != buttonLastRaw_ && (now - buttonLastChangeMs_) > kDebounceMs) {
            buttonLastChangeMs_ = now;
            buttonLastRaw_ = down;
            if (down) pressedEdge = true; // solo se reporta el flanco de BAJADA
        }
        return pressedEdge;
    }

    static constexpr unsigned long kDebounceMs = 30;

    uint8_t pinClk_;
    uint8_t pinDt_;
    uint8_t pinButton_;
    uint8_t stepsPerDetent_;

    volatile int32_t pulses_ = 0; // acumulado por la ISR desde el ultimo read()
    volatile uint8_t state_ = 0;  // ultimo estado de 2 bits (CLK,DT) visto por la ISR
    int32_t pendingPulses_ = 0;   // resto sin llegar a un detente completo, ver read()

    bool buttonLastRaw_ = false;
    unsigned long buttonLastChangeMs_ = 0;

    // Puntero estatico a la unica instancia activa, ver comentario de
    // cabecera sobre por que la ISR no puede capturar 'this' de forma
    // normal. 'inline' (C++17, ver build_flags en platformio.ini) evita
    // tener que anadir una definicion fuera de linea en un .cpp aparte
    // solo para esto -- el resto del proyecto es header-only.
    static inline EspRotaryEncoderInput* instance_ = nullptr;
};
