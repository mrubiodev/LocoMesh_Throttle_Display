#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ICommandStationClient.h"
#include "../../domain/Locomotive.h"
#include "../EncoderMenu.h"

// ============================================================================
// FunctionsScreen
//
// Cuadricula de botones F0-F11 que envian LAN_X_SET_LOCO_FUNCTION.
// Misma filosofia que ThrottleScreen: solo interfaces + callback de retorno.
// ============================================================================
class FunctionsScreen : public IScreen {
public:
    using NavigateCallback = std::function<void()>;

    FunctionsScreen(IDisplay& display, ICommandStationClient& station,
                      Locomotive& loco, NavigateCallback onBack)
        : display_(display), station_(station), loco_(loco), onBack_(onBack) {}

    void onEnter() override {
        display_.clear(Color::Black);
        display_.drawText(10, 10, "Funciones - Loco #" + String(loco_.address()),
                           Color::White, 1);
        drawGrid();
        drawBackButton();

        // Encoder: mismo orden que onTouch() (F0..F11, luego Volver -- ver
        // hitTest ahi). Los Rect se calculan en tiempo de ejecucion
        // (cellRect()/backRect()), asi que a diferencia de SettingsScreen
        // el array no puede ser 'static constexpr': se rellena aqui en un
        // miembro propio que sigue vivo mientras dure la pantalla.
        for (uint8_t i = 0; i < kFunctionsShown; ++i) {
            Rect r = cellRect(i);
            encoderItems_[i] = {r.x, r.y, r.w, r.h};
        }
        Rect back = backRect();
        encoderItems_[kFunctionsShown] = {back.x, back.y, back.w, back.h};
        menu_.setItems(encoderItems_, kFunctionsShown + 1);
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, backRect())) {
            if (onBack_) onBack_();
            return;
        }
        for (uint8_t i = 0; i < kFunctionsShown; ++i) {
            Rect r = cellRect(i);
            if (hitTest(point, r)) {
                loco_.toggleFunction(i);
                station_.setLocoFunction(loco_.address(), i, loco_.function(i));
                drawCell(i);
                return;
            }
        }
    }

    const char* name() const override { return "FunctionsScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    struct Rect { int16_t x, y, w, h; };
    static constexpr uint8_t kFunctionsShown = 12; // F0..F11
    static constexpr uint8_t kCols = 3;
    static constexpr int16_t kCellW = 70;
    static constexpr int16_t kCellH = 50;
    static constexpr int16_t kGridTop = 40;

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    Rect cellRect(uint8_t index) const {
        uint8_t col = index % kCols;
        uint8_t row = index / kCols;
        return {static_cast<int16_t>(10 + col * (kCellW + 5)),
                static_cast<int16_t>(kGridTop + row * (kCellH + 5)),
                kCellW, kCellH};
    }

    Rect backRect() const { return {10, 260, 220, 40}; }

    void drawGrid() {
        for (uint8_t i = 0; i < kFunctionsShown; ++i) drawCell(i);
    }

    void drawCell(uint8_t index) {
        Rect r = cellRect(index);
        bool on = loco_.function(index);
        display_.drawButton(r.x, r.y, r.w, r.h, "F" + String(index),
                             on ? Color::Green : Color::DarkGray,
                             Color::White);
    }

    void drawBackButton() {
        Rect r = backRect();
        display_.drawButton(r.x, r.y, r.w, r.h, "Volver", Color::Blue, Color::White);
    }

    IDisplay& display_;
    ICommandStationClient& station_;
    Locomotive& loco_;
    NavigateCallback onBack_;
    EncoderMenu menu_;
    EncoderMenu::Item encoderItems_[kFunctionsShown + 1]; // F0..F11 + Volver
};
