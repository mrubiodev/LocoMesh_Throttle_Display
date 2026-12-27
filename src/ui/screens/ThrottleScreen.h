#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ICommandStationClient.h"
#include "../../domain/Locomotive.h"

// ============================================================================
// ThrottleScreen
//
// Pantalla principal: velocidad, direccion y parada de emergencia de una
// locomotora. Depende solo de interfaces (IDisplay, ICommandStationClient),
// nunca de Ili9341Display ni Z21Client directamente (DIP).
//
// La navegacion a otras pantallas (funciones, desvios) se resuelve con
// callbacks inyectados, para no acoplar esta clase a ScreenManager ni a
// las demas pantallas concretas (mantiene el Open/Closed Principle).
// ============================================================================
class ThrottleScreen : public IScreen {
public:
    using NavigateCallback = std::function<void()>;

    ThrottleScreen(IDisplay& display, ICommandStationClient& station,
                    Locomotive& loco, NavigateCallback onOpenFunctions,
                    NavigateCallback onOpenTurnouts,
                    NavigateCallback onOpenLocoSelect,
                    NavigateCallback onOpenSettings)
        : display_(display),
          station_(station),
          loco_(loco),
          onOpenFunctions_(onOpenFunctions),
          onOpenTurnouts_(onOpenTurnouts),
          onOpenLocoSelect_(onOpenLocoSelect),
          onOpenSettings_(onOpenSettings) {}

    void onEnter() override {
        display_.clear(Color::Black);
        drawStaticLayout();
        drawDynamicState();
    }

    void update() override {
        // Punto de extension: refrescar estado si llega info de otra fuente
        // (p.ej. otro throttle controlando la misma loco vía LAN_X_LOCO_INFO).
    }

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, kBtnSpeedUp)) {
            changeSpeed(+5);
        } else if (hitTest(point, kBtnSpeedDown)) {
            changeSpeed(-5);
        } else if (hitTest(point, kBtnDirection)) {
            loco_.toggleDirection();
            pushSpeedToStation();
            drawDynamicState();
        } else if (hitTest(point, kBtnEStop)) {
            loco_.emergencyStop();
            station_.emergencyStopLoco(loco_.address(), loco_.direction());
            drawDynamicState();
        } else if (hitTest(point, kBtnFunctions) && onOpenFunctions_) {
            onOpenFunctions_();
        } else if (hitTest(point, kBtnTurnouts) && onOpenTurnouts_) {
            onOpenTurnouts_();
        } else if (hitTest(point, kBtnLocoLabel) && onOpenLocoSelect_) {
            onOpenLocoSelect_();
        } else if (hitTest(point, kBtnSettings) && onOpenSettings_) {
            onOpenSettings_();
        }
    }

    // Se llama desde main.cpp cuando llega un LAN_X_LOCO_INFO con el estado
    // real de la loco (ver ICommandStationClient::setLocoInfoCallback).
    // Mantiene la UI sincronizada aunque otro throttle mueva la misma loco.
    void refreshFromStation(const LocoInfo& info) {
        if (info.address != loco_.address()) return; // no es nuestra loco activa
        loco_.setSpeedStep(info.speedStep);
        loco_.setDirection(info.direction);
        for (uint8_t i = 0; i < Locomotive::kFunctionCount &&
                             i < LocoInfo::kFunctionCount; ++i) {
            loco_.setFunction(i, info.functions[i]);
        }
        drawDynamicState();
    }

    void refreshCurrentState() { drawStaticLayout(); drawDynamicState(); }

    const char* name() const override { return "ThrottleScreen"; }

    // --- Encoder rotativo (ver IScreen::onEncoderRotate/onEncoderButton) ---
    //
    // Primera pantalla en implementar esto (fase 1, ver comentario en
    // IScreen.h): tiene sentido empezar aqui porque velocidad es
    // exactamente el tipo de valor que un encoder controla mejor que un
    // touchscreen (ajuste fino, sin tener que acertar un pixel concreto
    // ni repetir taps). El resto de pantallas (navegacion tipo
    // menu/lista) queda para la fase 2.
    void onEncoderRotate(int16_t steps) override {
        // 1 detente = 1 paso de velocidad (ajuste fino), a diferencia de
        // los botones +/- tactiles (kBtnSpeedUp/Down) que dan saltos de
        // 5 -- son dos formas de tocar el mismo valor, no hace falta que
        // coincidan: el encoder es precisamente para el ajuste que los
        // botones tactiles no cubren bien.
        changeSpeed(steps);
    }

    // Pulsar el encoder = parada de emergencia. Es la unica accion de
    // este proyecto donde "sin mirar la pantalla, a ciegas, con un solo
    // gesto" importa de verdad (a diferencia de p.ej. "cambiar
    // direccion", que puede esperar a un toque normal): mismo espiritu
    // que el boton de E-stop DEDICADO del proyecto hermano
    // (Z21-Mega-GateWay), aqui reutilizando el pulsador del encoder
    // porque esta placa no tiene un boton fisico aparte para eso.
    void onEncoderButton() override {
        loco_.emergencyStop();
        station_.emergencyStopLoco(loco_.address(), loco_.direction());
        drawDynamicState();
    }

private:
    struct Rect { int16_t x, y, w, h; };

    static constexpr Rect kBtnSpeedUp    = {170, 90, 60, 60};
    static constexpr Rect kBtnSpeedDown  = {10, 90, 60, 60};
    static constexpr Rect kBtnDirection  = {80, 90, 80, 60};
    static constexpr Rect kBtnEStop      = {10, 250, 220, 50};
    static constexpr Rect kBtnFunctions  = {10, 160, 105, 40};
    static constexpr Rect kBtnTurnouts   = {125, 160, 105, 40};
    // Ancho reducido (antes 220, hasta x=230) para dejar libre la columna
    // x=165..238 donde StatusBar pinta sus chips de WiFi/Z21 (ver
    // ui/StatusBar.h). El resto de pantallas solo tienen texto corto en
    // esa fila y no necesitan este ajuste.
    static constexpr Rect kBtnLocoLabel  = {10, 10, 150, 25};
    // Hueco libre entre kBtnTurnouts (termina en y=200) y kBtnEStop
    // (empieza en y=250): sitio natural para el acceso a Ajustes sin
    // reflow del resto de la pantalla.
    static constexpr Rect kBtnSettings   = {10, 210, 220, 35};

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    // int16_t (no int8_t): admite tanto los saltos de +/-5 de los
    // botones tactiles como steps del encoder, que en un giro rapido
    // pueden acumular mas de 127 detentes entre dos read() (ver
    // EncoderState::steps) sin desbordar.
    void changeSpeed(int16_t delta) {
        int newSpeed = static_cast<int>(loco_.speedStep()) + delta;
        if (newSpeed < 0) newSpeed = 0;
        if (newSpeed > Locomotive::kMaxSpeedSteps) newSpeed = Locomotive::kMaxSpeedSteps;
        loco_.setSpeedStep(static_cast<uint8_t>(newSpeed));
        pushSpeedToStation();
        drawDynamicState();
    }

    void pushSpeedToStation() {
        station_.setLocoSpeed(loco_.address(), loco_.speedStep(), loco_.direction());
    }

    void drawStaticLayout() {
        display_.drawButton(kBtnLocoLabel.x, kBtnLocoLabel.y, kBtnLocoLabel.w,
                             kBtnLocoLabel.h, "Loco #" + String(loco_.address()) + " (cambiar)",
                             Color::Blue, Color::White);
        display_.drawButton(kBtnSpeedDown.x, kBtnSpeedDown.y, kBtnSpeedDown.w,
                             kBtnSpeedDown.h, "-", Color::DarkGray, Color::White);
        display_.drawButton(kBtnSpeedUp.x, kBtnSpeedUp.y, kBtnSpeedUp.w,
                             kBtnSpeedUp.h, "+", Color::DarkGray, Color::White);
        display_.drawButton(kBtnFunctions.x, kBtnFunctions.y, kBtnFunctions.w,
                             kBtnFunctions.h, "Funciones", Color::Blue, Color::White);
        display_.drawButton(kBtnTurnouts.x, kBtnTurnouts.y, kBtnTurnouts.w,
                             kBtnTurnouts.h, "Desvios", Color::Blue, Color::White);
        display_.drawButton(kBtnEStop.x, kBtnEStop.y, kBtnEStop.w, kBtnEStop.h,
                             "PARADA", Color::Red, Color::White);
        display_.drawButton(kBtnSettings.x, kBtnSettings.y, kBtnSettings.w,
                             kBtnSettings.h, "Ajustes", Color::DarkGray, Color::White);
    }

    void drawDynamicState() {
        // Limpia solo la franja donde va el estado variable, para no
        // repintar toda la pantalla (evita parpadeo).
        display_.drawRect(0, 40, display_.width(), 45, Color::Black, true);

        String dirLabel = (loco_.direction() == Direction::Forward) ? "ADELANTE" : "ATRAS";
        display_.drawText(10, 45, "Vel: " + String(loco_.speedStep()) + "/126",
                           Color::White, 2);
        display_.drawText(10, 65, dirLabel, Color::Yellow, 1);

        display_.drawButton(kBtnDirection.x, kBtnDirection.y, kBtnDirection.w,
                             kBtnDirection.h, dirLabel, Color::Orange, Color::Black);
    }

    IDisplay& display_;
    ICommandStationClient& station_;
    Locomotive& loco_;
    NavigateCallback onOpenFunctions_;
    NavigateCallback onOpenTurnouts_;
    NavigateCallback onOpenLocoSelect_;
    NavigateCallback onOpenSettings_;
};
