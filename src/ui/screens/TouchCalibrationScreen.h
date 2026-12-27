#pragma once

#include <functional>
#include <algorithm>
#include <cstdlib>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ITouchInput.h"

// ============================================================================
// TouchCalibrationScreen
//
// Asistente de 4 pasos: pide tocar cada esquina de la pantalla (en el orden
// arriba-izq, arriba-der, abajo-izq, abajo-der) y calcula una TouchCalibration
// COMPLETA a partir de las lecturas CRUDAS (TouchPoint::rawX/rawY):
//
//   1. Si los ejes estan intercambiados (swapAxes): se compara cuanto varia
//      rawX y cuanto varia rawY al desplazarse en horizontal (TL->TR y
//      BL->BR). Si rawY varia mas que rawX en ese movimiento, el panel
//      tiene los ejes cruzados.
//   2. Si cada eje (ya sin intercambiar) esta invertido (invertX/invertY):
//      se comprueba si el valor crudo AUMENTA o DISMINUYE en el sentido
//      esperado (izq->der para X, arriba->abajo para Y).
//   3. El rango [min,max] de cada eje, una vez aplicada la correccion
//      anterior: minimo/maximo real observado en las cuatro esquinas,
//      igual que el procedimiento manual de
//      docs/03-pinout-y-calibracion.md, pero ahora tambien
//      corrige swap/invert automaticamente en vez de requerir editar
//      macros en PinConfig.h y volver a flashear.
//
// Importante: esta pantalla NO debe compartir StatusBar (ver ui/StatusBar.h)
// porque su chip ocupa la esquina superior derecha, justo donde cae uno de
// los objetivos de calibracion. main.cpp se encarga de no llamar a
// StatusBar::update() mientras esta pantalla este activa.
//
// SI hay salida por encoder A PROPOSITO (solo el pulsador, cancelar):
// aunque el resto de esta pantalla usa rawX/rawY por el mismo motivo de
// siempre, el boton "Cancelar" en pantalla NO puede fiarse de
// point.x/point.y (son las coordenadas YA CALIBRADAS, precisamente lo
// que puede estar mal si estamos aqui) -- con una calibracion mala,
// CUALQUIER toque fisico puede traducirse a un point.x/point.y que caiga
// dentro del rectangulo de Cancelar, haciendo que el primer toque de la
// diana se interprete como "cancelar" antes de registrar nada (bug real,
// visto en campo: "toco la primera diana y se sale solo"). El pulsador
// del encoder no tiene ese problema (es un boton fisico independiente,
// no pasa por touch en absoluto), asi que es la UNICA via de cancelar
// fiable mientras el touch pueda estar mal calibrado -- ver
// onEncoderButton() mas abajo. El giro sigue sin hacer nada (no hay
// "menu" que navegar en un asistente de 4 pasos).
// ============================================================================
class TouchCalibrationScreen : public IScreen {
public:
    using FinishedCallback = std::function<void(const TouchCalibration& calibration)>;
    using NavigateCallback = std::function<void()>;

    TouchCalibrationScreen(IDisplay& display, ITouchInput& touch,
                             FinishedCallback onFinished, NavigateCallback onCancel)
        : display_(display), touch_(touch), onFinished_(onFinished),
          onCancel_(onCancel), step_(0) {}

    void onEnter() override {
        step_ = 0;
        awaitingExitTouch_ = false;
        display_.clear(Color::Black);
        drawInstructions();
        drawTarget();
        drawCancelButton();
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        // Tras completar los 4 pasos, cualquier toque simplemente vuelve a
        // Ajustes; step_ ya vale kStepCount y no debe usarse como indice
        // de rawPoints_.
        if (awaitingExitTouch_) {
            if (onCancel_) onCancel_();
            return;
        }

        // NO se comprueba kCancelRect aqui via touch: point.x/point.y son
        // las coordenadas YA CALIBRADAS, exactamente lo que puede estar
        // mal si estamos en esta pantalla -- ver comentario de cabecera.
        // Cancelar solo funciona por el pulsador del encoder
        // (onEncoderButton() mas abajo), que no depende de calibracion.

        // Cualquier otro toque durante el paso actual se interpreta como el
        // intento de tocar la diana (no se exige acertar exactamente el
        // pixel del objetivo: con una calibracion mala point.x/point.y
        // pueden estar muy desviados o incluso fuera de rango, por eso el
        // asistente solo usa point.rawX/rawY, nunca point.x/point.y).
        rawPoints_[step_].x = point.rawX;
        rawPoints_[step_].y = point.rawY;
        ++step_;

        if (step_ >= kStepCount) {
            finishCalibration();
        } else {
            drawInstructions();
            drawTarget();
        }
    }

    const char* name() const override { return "TouchCalibrationScreen"; }

    // Unica via de cancelar fiable mientras el touch pueda estar mal
    // calibrado, ver comentario de cabecera. Funciona en cualquier paso,
    // incluido awaitingExitTouch_ (ahi ya es indiferente: cualquier
    // entrada, touch o encoder, vuelve a Ajustes por igual).
    void onEncoderButton() override {
        if (onCancel_) onCancel_();
    }

private:
    struct Rect { int16_t x, y, w, h; };
    struct RawPoint { int16_t x = 0; int16_t y = 0; };

    static constexpr uint8_t kStepCount = 4; // arriba-izq, arriba-der, abajo-izq, abajo-der
    static constexpr int16_t kTargetInset = 18; // margen desde el borde real para que la diana se vea entera
    static constexpr int16_t kTargetSize = 14;  // brazo de la cruz (mitad de su ancho/alto)
    static constexpr Rect kCancelRect = {10, 270, 220, 40};

    // Posicion en pantalla (ya mapeada, solo para dibujar la diana) del
    // paso actual. El orden importa: debe coincidir con como se interpretan
    // rawPoints_[0..3] en finishCalibration() (TL, TR, BL, BR).
    struct TargetSpec { int16_t x, y; const char* instruction; };
    TargetSpec currentTarget() const {
        int16_t left = kTargetInset;
        int16_t right = display_.width() - 1 - kTargetInset;
        int16_t top = kTargetInset;
        int16_t bottom = display_.height() - 1 - kTargetInset;
        switch (step_) {
            case 0: return {left, top, "Toca la esquina SUPERIOR IZQUIERDA"};
            case 1: return {right, top, "Toca la esquina SUPERIOR DERECHA"};
            case 2: return {left, bottom, "Toca la esquina INFERIOR IZQUIERDA"};
            default: return {right, bottom, "Toca la esquina INFERIOR DERECHA"};
        }
    }

    void drawInstructions() {
        display_.drawRect(0, 0, display_.width(), 100, Color::Black, true);
        display_.drawText(10, 10, "Calibracion de pantalla", Color::White, 1);
        display_.drawText(10, 30, String(step_ + 1) + "/" + String(kStepCount),
                           Color::Yellow, 1);
        display_.drawText(10, 55, currentTarget().instruction, Color::White, 1);
    }

    void drawTarget() {
        TargetSpec target = currentTarget();
        // Cruz simple compuesta por dos rectangulos finos, en vez de un
        // drawLine dedicado: IDisplay solo expone drawRect/drawButton
        // (ver core/IDisplay.h) y no merece la pena ampliar la interfaz
        // (ISP) solo para esta pantalla.
        display_.drawRect(target.x - kTargetSize, target.y - 1, kTargetSize * 2, 3,
                           Color::Orange, true);
        display_.drawRect(target.x - 1, target.y - kTargetSize, 3, kTargetSize * 2,
                           Color::Orange, true);
    }

    void drawCancelButton() {
        // Se sigue dibujando como referencia visual de "aqui abajo hay
        // una opcion de cancelar", pero la etiqueta deja claro que es por
        // el mando, no tocando -- ver motivo en el comentario de cabecera
        // y en onTouch()/onEncoderButton().
        display_.drawButton(kCancelRect.x, kCancelRect.y, kCancelRect.w,
                             kCancelRect.h, "Cancelar (pulsa el mando)",
                             Color::DarkGray, Color::White);
    }

    void finishCalibration() {
        const RawPoint& tl = rawPoints_[0];
        const RawPoint& tr = rawPoints_[1];
        const RawPoint& bl = rawPoints_[2];
        const RawPoint& br = rawPoints_[3];

        TouchCalibration calibration;

        // 1) Deteccion de ejes intercambiados: al movernos en horizontal
        // (TL->TR, BL->BR) el eje crudo que MAS varia es el que realmente
        // corresponde al eje X de pantalla.
        int16_t horizDeltaRawX = std::abs(tr.x - tl.x) + std::abs(br.x - bl.x);
        int16_t horizDeltaRawY = std::abs(tr.y - tl.y) + std::abs(br.y - bl.y);
        calibration.swapAxes = horizDeltaRawY > horizDeltaRawX;

        // Coordenada "logica" (ya con el posible intercambio aplicado, pero
        // TODAVIA sin invertir) de cada esquina.
        auto logicalX = [&](const RawPoint& p) { return calibration.swapAxes ? p.y : p.x; };
        auto logicalY = [&](const RawPoint& p) { return calibration.swapAxes ? p.x : p.y; };

        // 2) Deteccion de inversion: el valor logico debe CRECER en el
        // sentido natural (izq->der en X, arriba->abajo en Y). Si decrece,
        // el eje esta invertido.
        int32_t deltaX = (logicalX(tr) - logicalX(tl)) + (logicalX(br) - logicalX(bl));
        int32_t deltaY = (logicalY(bl) - logicalY(tl)) + (logicalY(br) - logicalY(tr));
        calibration.invertX = deltaX < 0;
        calibration.invertY = deltaY < 0;

        // 3) Rango [min,max] real, ya con swap+invert aplicados a las
        // cuatro esquinas (para que sea directamente comparable con lo que
        // Xpt2046TouchInput::read() calculara con esta misma calibracion).
        auto correctedX = [&](const RawPoint& p) {
            int16_t v = logicalX(p);
            return calibration.invertX ? static_cast<int16_t>(4095 - v) : v;
        };
        auto correctedY = [&](const RawPoint& p) {
            int16_t v = logicalY(p);
            return calibration.invertY ? static_cast<int16_t>(4095 - v) : v;
        };
        calibration.rawXMin = std::min({correctedX(tl), correctedX(tr), correctedX(bl), correctedX(br)});
        calibration.rawXMax = std::max({correctedX(tl), correctedX(tr), correctedX(bl), correctedX(br)});
        calibration.rawYMin = std::min({correctedY(tl), correctedY(tr), correctedY(bl), correctedY(br)});
        calibration.rawYMax = std::max({correctedY(tl), correctedY(tr), correctedY(bl), correctedY(br)});

        touch_.setCalibration(calibration); // efecto inmediato, sin reiniciar

        display_.clear(Color::Black);
        display_.drawText(10, 10, "Calibracion completada", Color::Green, 1);
        display_.drawText(10, 30, "Guardando...", Color::White, 1);

        if (onFinished_) onFinished_(calibration); // main.cpp persiste con ISettingsStore

        display_.drawRect(0, 30, display_.width(), 20, Color::Black, true);
        display_.drawText(10, 30, "Guardado. Toca para volver.", Color::Yellow, 1);
        awaitingExitTouch_ = true;
    }

    IDisplay& display_;
    ITouchInput& touch_;
    FinishedCallback onFinished_;
    NavigateCallback onCancel_;
    uint8_t step_;
    RawPoint rawPoints_[kStepCount];
    bool awaitingExitTouch_ = false;
};
