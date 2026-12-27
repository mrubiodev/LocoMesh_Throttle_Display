#pragma once

#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include "../../core/ITouchInput.h"
#include "../../config/PinConfig.h"

// ============================================================================
// Xpt2046TouchInput
//
// Implementacion concreta de ITouchInput. Traduce las coordenadas crudas del
// XPT2046 (0-4095 tipico) a coordenadas de pantalla (0-239 / 0-319).
//
// Dos correcciones de hardware, antes fijas en el codigo, ahora viven en
// calibration_ (TouchCalibration) y por tanto son ajustables en caliente
// desde TouchCalibrationScreen sin recompilar:
//
//   1. Que ejes intercambiar/invertir (swapAxes/invertX/invertY): el panel
//      resistivo puede estar montado con X/Y cruzados o en sentido
//      contrario segun la unidad fisica.
//   2. El rango [min,max] de cada eje una vez corregido el paso anterior.
//
// Se siguen usando TOUCH_SWAP_AXES/TOUCH_X_INVERT/TOUCH_Y_INVERT de
// PinConfig.h como valor de PARTIDA (constructor), por si el usuario
// prefiere fijarlos a mano sin pasar por el asistente; en cuanto se
// ejecuta Ajustes > Calibrar pantalla, o se carga una calibracion
// guardada via ISettingsStore, esos macros dejan de tener efecto (la
// calibracion persistida/en memoria tiene prioridad).
//
// IMPORTANTE (fix de hardware, no tocar sin motivo): se usa modo de
// sondeo puro (pin IRQ = 255, ver constructor) porque en varias unidades
// LOLIN TFT la linea T_IRQ no esta correctamente enlazada/estable, lo que
// hacia que tirqTouched() devolviera falso permanentemente y la pantalla
// pareciera no reaccionar al touch. Ver docs/03-pinout-y-calibracion.md.
// ============================================================================
class Xpt2046TouchInput : public ITouchInput {
public:
    Xpt2046TouchInput() : ts_(PIN_TOUCH_CS, 255) {
        calibration_.swapAxes = TOUCH_SWAP_AXES;
        calibration_.invertX = TOUCH_X_INVERT;
        calibration_.invertY = TOUCH_Y_INVERT;
    }

    bool begin() override {
        ts_.begin();
        ts_.setRotation(TOUCH_ROTATION);
        return true;
    }

    TouchPoint read() override {
        TouchPoint point;
        if (ts_.touched()) {
            TS_Point raw = ts_.getPoint();
            // rawX/rawY viajan SIN procesar (ni swap ni invert ni mapeo):
            // TouchCalibrationScreen los necesita asi para poder deducir
            // la calibracion correcta desde cero, incluso si la
            // calibracion actual es completamente erronea.
            point.rawX = raw.x;
            point.rawY = raw.y;

            int16_t x = calibration_.swapAxes ? raw.y : raw.x;
            int16_t y = calibration_.swapAxes ? raw.x : raw.y;
            if (calibration_.invertX) x = 4095 - x;
            if (calibration_.invertY) y = 4095 - y;

            point.x = constrain(
                map(x, calibration_.rawXMin, calibration_.rawXMax, 0, SCREEN_WIDTH - 1),
                0, SCREEN_WIDTH - 1);
            point.y = constrain(
                map(y, calibration_.rawYMin, calibration_.rawYMax, 0, SCREEN_HEIGHT - 1),
                0, SCREEN_HEIGHT - 1);
            point.pressed = true;

#ifdef TOUCH_DEBUG
            Serial.print("TOUCH raw=");
            Serial.print(raw.x);
            Serial.print(",");
            Serial.print(raw.y);
            Serial.print(" corregido=");
            Serial.print(x);
            Serial.print(",");
            Serial.print(y);
            Serial.print(" mapeado=");
            Serial.print(point.x);
            Serial.print(",");
            Serial.println(point.y);
#endif
        }
        return point;
    }

    void setCalibration(const TouchCalibration& calibration) override {
        calibration_ = calibration;
    }

    TouchCalibration calibration() const override { return calibration_; }

private:
    // Arranca con los macros de PinConfig.h (ver constructor) y se
    // sustituye por completo en cuanto main.cpp carga una calibracion
    // guardada o el usuario completa el asistente de calibracion.
    TouchCalibration calibration_;

    XPT2046_Touchscreen ts_;
};
