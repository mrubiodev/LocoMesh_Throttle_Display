#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ICommandStationClient.h"
#include "../../domain/Turnout.h"
#include "../EncoderMenu.h"

// ============================================================================
// TurnoutScreen
//
// Lista de desvios con boton de alternar recto/desviado. Recibe un array
// de Turnout ya configurado desde la capa de aplicacion (app owns the data,
// SRP: esta pantalla solo sabe pintar y reenviar toques).
// ============================================================================
class TurnoutScreen : public IScreen {
public:
    using NavigateCallback = std::function<void()>;

    TurnoutScreen(IDisplay& display, ICommandStationClient& station,
                   Turnout* turnouts, uint8_t turnoutCount,
                   NavigateCallback onBack)
        : display_(display), station_(station), turnouts_(turnouts),
          turnoutCount_(turnoutCount), onBack_(onBack) {}

    void onEnter() override {
        display_.clear(Color::Black);
        display_.drawText(10, 10, "Desvios", Color::White, 2);
        for (uint8_t i = 0; i < turnoutCount_; ++i) drawRow(i);
        drawBackButton();

        // Encoder: mismo orden que onTouch() (filas de desvio, luego
        // Volver). turnoutCount_ es dinamico (llega por constructor desde
        // main.cpp), por eso el tope kMaxEncoderItems: de sobra para lo
        // que cabe en pantalla sin scroll (con kRowH=45 no caben ni 6
        // filas + Volver en 320px de alto), asi que nunca se alcanza en
        // la practica -- es solo el tamano del array, no un limite nuevo.
        uint8_t shown = turnoutCount_ < kMaxEncoderItems - 1
                            ? turnoutCount_ : static_cast<uint8_t>(kMaxEncoderItems - 1);
        for (uint8_t i = 0; i < shown; ++i) {
            Rect r = rowRect(i);
            encoderItems_[i] = {r.x, r.y, r.w, r.h};
        }
        Rect back = backRect();
        encoderItems_[shown] = {back.x, back.y, back.w, back.h};
        menu_.setItems(encoderItems_, static_cast<uint8_t>(shown + 1));
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, backRect())) {
            if (onBack_) onBack_();
            return;
        }
        for (uint8_t i = 0; i < turnoutCount_; ++i) {
            if (hitTest(point, rowRect(i))) {
                turnouts_[i].toggle();
                station_.setTurnout(turnouts_[i].address(),
                                     turnouts_[i].state() == TurnoutState::Diverging);
                drawRow(i);
                return;
            }
        }
    }

    // Se llama desde main.cpp cuando llega un LAN_X_TURNOUT_INFO (respuesta
    // a un toque propio, o notificacion porque otro cliente movio el mismo
    // desvio). Igual que ThrottleScreen::refreshFromStation(), NO se llama
    // si esta pantalla no es la visible (ver onTurnoutInfoReceived en
    // main.cpp) -- aqui solo se localiza el Turnout por direccion y se
    // repinta su fila.
    void refreshFromStation(const TurnoutInfo& info) {
        if (!info.known) return; // NotSwitched/Invalid: sin posicion fiable, no tocar la UI
        for (uint8_t i = 0; i < turnoutCount_; ++i) {
            if (turnouts_[i].address() == info.address) {
                turnouts_[i].setState(info.state);
                drawRow(i);
                return;
            }
        }
    }

    const char* name() const override { return "TurnoutScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    struct Rect { int16_t x, y, w, h; };
    static constexpr int16_t kRowH = 45;
    static constexpr int16_t kTop = 40;
    static constexpr uint8_t kMaxEncoderItems = 16; // ver comentario en onEnter()

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    Rect rowRect(uint8_t index) const {
        return {10, static_cast<int16_t>(kTop + index * (kRowH + 5)), 220, kRowH};
    }

    Rect backRect() const { return {10, 270, 220, 40}; }

    void drawRow(uint8_t index) {
        Rect r = rowRect(index);
        const Turnout& t = turnouts_[index];
        String label = t.label().length() ? t.label() : ("Desvio " + String(t.address()));
        label += t.state() == TurnoutState::Diverging ? " [DESV]" : " [RECTO]";
        Color fill = t.state() == TurnoutState::Diverging ? Color::Orange : Color::Green;
        display_.drawButton(r.x, r.y, r.w, r.h, label, fill, Color::Black);
    }

    void drawBackButton() {
        Rect r = backRect();
        display_.drawButton(r.x, r.y, r.w, r.h, "Volver", Color::Blue, Color::White);
    }

    IDisplay& display_;
    ICommandStationClient& station_;
    Turnout* turnouts_;
    uint8_t turnoutCount_;
    NavigateCallback onBack_;
    EncoderMenu menu_;
    EncoderMenu::Item encoderItems_[kMaxEncoderItems];
};
