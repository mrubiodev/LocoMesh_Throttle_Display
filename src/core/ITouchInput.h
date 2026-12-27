#pragma once

#include <Arduino.h>

// ============================================================================
// TouchPoint
//
// Punto de contacto reportado por ITouchInput. Incluye tanto la coordenada
// ya calibrada y mapeada a pantalla (x, y) como la lectura ADC cruda tal
// cual la entrega el controlador XPT2046, SIN aplicar swap/invert/mapeo
// (rawX, rawY).
//
// El campo raw existe para que TouchCalibrationScreen pueda calcular una
// calibracion nueva (incluyendo deteccion de ejes invertidos o
// intercambiados) sin depender de un metodo adicional en la interfaz
// (ISP: un unico read() basta). El resto de pantallas ignoran rawX/rawY
// y solo usan x/y.
// ============================================================================
struct TouchPoint {
    int16_t x = -1;    // coordenada calibrada, mapeada a pantalla (0..width-1)
    int16_t y = -1;    // coordenada calibrada, mapeada a pantalla (0..height-1)
    int16_t rawX = -1; // lectura ADC cruda del XPT2046 (0-4095 tipico), SIN swap/invert
    int16_t rawY = -1;
    bool pressed = false;
};

// ============================================================================
// TouchCalibration
//
// Todo lo necesario para traducir una lectura cruda del XPT2046 a una
// coordenada de pantalla correcta: que ejes intercambiar/invertir (el
// panel resistivo puede estar montado con X/Y cruzados o en sentido
// contrario segun la unidad) y el rango [min,max] de cada eje una vez
// corregido el orden/sentido.
//
// Vive en core/ (no en infrastructure/) porque es parte del contrato de
// ITouchInput: cualquier implementacion (XPT2046 u otra) debe poder
// recibir y exponer estos valores, y ISettingsStore necesita conocer el
// tipo para persistirlo sin depender de Xpt2046TouchInput.
//
// Los valores por defecto (sin intercambiar/invertir, 200-3900) son
// aproximaciones tipicas de XPT2046, no una calibracion exacta de ninguna
// unidad concreta; se sustituyen por los que resulten de
// TouchCalibrationScreen (asistente de 4 esquinas) o, si el usuario los
// conoce de antemano, por los definidos manualmente en PinConfig.h.
// ============================================================================
struct TouchCalibration {
    bool swapAxes = false; // true si el eje X logico de pantalla corresponde
                            // al rawY del panel (y viceversa)
    bool invertX = false;  // true si rawX (tras aplicar swapAxes) decrece
                            // cuando la coordenada de pantalla X crece
    bool invertY = false;  // idem para Y
    int16_t rawXMin = 200;
    int16_t rawXMax = 3900;
    int16_t rawYMin = 200;
    int16_t rawYMax = 3900;
};

// ============================================================================
// ITouchInput (puerto)
//
// Abstrae la lectura de touch. Las pantallas (screens) consultan esta
// interfaz para saber donde toco el usuario, sin conocer XPT2046 ni SPI.
// ============================================================================
class ITouchInput {
public:
    virtual ~ITouchInput() = default;

    virtual bool begin() = 0;
    // Devuelve el punto tocado. x/y ya estan calibrados/mapeados a
    // coordenadas de pantalla; pressed=false si no hay contacto en este
    // ciclo. rawX/rawY acompanan siempre que pressed=true.
    virtual TouchPoint read() = 0;

    // Sustituye la calibracion activa (p.ej. tras cargarla de
    // ISettingsStore en el arranque, o tras completar el asistente de
    // TouchCalibrationScreen). Efecto inmediato sobre las siguientes
    // llamadas a read().
    virtual void setCalibration(const TouchCalibration& calibration) = 0;

    // Calibracion actualmente en uso (para poder mostrarla o guardarla).
    virtual TouchCalibration calibration() const = 0;
};
