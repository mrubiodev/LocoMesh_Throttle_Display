#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ISettingsStore.h"
#include "../EncoderMenu.h"

// ============================================================================
// LocoSelectScreen
//
// Dos modos:
//   - List:   direcciones "recientes" (ISettingsStore::loadRecentLocos,
//             mas usada primero) como botones de un toque, mas "Nueva
//             direccion" y "Volver". Es el modo de entrada si hay al
//             menos una reciente guardada.
//   - Keypad: teclado numerico para escribir una direccion nueva a mano
//             (0-9, borrar, confirmar) -- el comportamiento ORIGINAL de
//             esta pantalla, ahora con una flecha "Volver" extra arriba
//             a la izquierda (mismo sitio que WifiKeyboardScreen) que
//             regresa a List si hay recientes, o llama a onBack_
//             directamente si no las hay (p.ej. primer uso: no tiene
//             sentido un modo List vacio esperando a alguien).
//
// Recordar una direccion como "reciente" NO es responsabilidad de esta
// pantalla: main.cpp lo hace en onLocoAddressChosen() justo antes de
// llamar aqui a onConfirm_, tras cada eleccion (sea desde List o desde
// Keypad) -- mismo bajo acoplamiento que el resto de pantallas: esta
// clase solo pinta y devuelve una direccion, nunca decide que se
// persiste ni cuando.
//
// Deliberadamente SIN nombres personalizados por locomotora (solo
// "Loco #123", igual que TurnoutScreen sin label): anadir eso exigiria
// un teclado de texto, y el unico que hay (WifiKeyboardScreen) esta
// especializado en SSID/password. Si hace falta en el futuro, el primer
// paso seria generalizarlo a un teclado de texto reutilizable -- no se
// ha hecho aqui (YAGNI).
// ============================================================================
class LocoSelectScreen : public IScreen {
public:
    using ConfirmCallback = std::function<void(uint16_t address)>;
    using NavigateCallback = std::function<void()>;

    LocoSelectScreen(IDisplay& display, ISettingsStore& settings,
                      ConfirmCallback onConfirm, NavigateCallback onBack)
        : display_(display), settings_(settings), onConfirm_(onConfirm),
          onBack_(onBack), inputValue_(0) {}

    void onEnter() override {
        recentCount_ = settings_.loadRecentLocos(recents_);
        inputValue_ = 0;
        mode_ = recentCount_ > 0 ? Mode::List : Mode::Keypad;
        drawCurrentMode();
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        if (mode_ == Mode::List) {
            onTouchList(point);
        } else {
            onTouchKeypad(point);
        }
    }

    const char* name() const override { return "LocoSelectScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    enum class Mode { List, Keypad };
    struct Rect { int16_t x, y, w, h; };

    static constexpr int16_t kKeyW = 70;
    static constexpr int16_t kKeyH = 45;
    static constexpr int16_t kGridTop = 100;
    static constexpr int16_t kMaxAddress = 9999;

    static constexpr int16_t kListTop = 45;
    static constexpr int16_t kListRowH = 36;
    static constexpr int16_t kListRowGap = 5;

    static constexpr Rect kKeypadBackRect = {5, 5, 28, 22}; // solo visible en modo Keypad

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    void drawCurrentMode() {
        display_.clear(Color::Black);
        if (mode_ == Mode::List) {
            drawListMode();
        } else {
            drawKeypadMode();
        }
    }

    // ------------------------------------------------------------------
    // Modo List
    // ------------------------------------------------------------------

    // Filas: 0..recentCount_-1 = recientes, recentCount_ = "Nueva
    // direccion", recentCount_+1 = "Volver". Con
    // ISettingsStore::kMaxRecentLocos=4 son como mucho 6 filas de
    // kListRowH+kListRowGap=41px = 246px, sobra margen en los 320px de
    // alto sin necesitar scroll.
    Rect listRowRect(uint8_t index) const {
        return {10, static_cast<int16_t>(kListTop + index * (kListRowH + kListRowGap)),
                220, kListRowH};
    }

    uint8_t newAddressRowIndex() const { return recentCount_; }
    uint8_t backRowIndex() const { return static_cast<uint8_t>(recentCount_ + 1); }

    void drawListMode() {
        display_.drawText(10, 10, "Seleccionar locomotora", Color::White, 1);
        for (uint8_t i = 0; i < recentCount_; ++i) {
            Rect r = listRowRect(i);
            display_.drawButton(r.x, r.y, r.w, r.h, "Loco #" + String(recents_[i]),
                                 Color::DarkGray, Color::White);
        }
        Rect newRow = listRowRect(newAddressRowIndex());
        display_.drawButton(newRow.x, newRow.y, newRow.w, newRow.h,
                             "+ Nueva direccion", Color::Blue, Color::White);
        Rect backRow = listRowRect(backRowIndex());
        display_.drawButton(backRow.x, backRow.y, backRow.w, backRow.h,
                             "Volver", Color::DarkGray, Color::White);

        uint8_t itemCount = static_cast<uint8_t>(recentCount_ + 2);
        for (uint8_t i = 0; i < itemCount; ++i) {
            Rect r = listRowRect(i);
            encoderItems_[i] = {r.x, r.y, r.w, r.h};
        }
        menu_.setItems(encoderItems_, itemCount);
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void onTouchList(const TouchPoint& point) {
        for (uint8_t i = 0; i < recentCount_; ++i) {
            if (hitTest(point, listRowRect(i))) {
                if (onConfirm_) onConfirm_(recents_[i]);
                return;
            }
        }
        if (hitTest(point, listRowRect(newAddressRowIndex()))) {
            mode_ = Mode::Keypad;
            inputValue_ = 0;
            drawCurrentMode();
            return;
        }
        if (hitTest(point, listRowRect(backRowIndex()))) {
            if (onBack_) onBack_();
        }
    }

    // ------------------------------------------------------------------
    // Modo Keypad (comportamiento original de esta pantalla)
    // ------------------------------------------------------------------

    // Distribuye 0-9 en una cuadricula de 3 columnas (estilo teclado
    // telefonico simplificado): 1 2 3 / 4 5 6 / 7 8 9 / [<-] 0 [OK]
    Rect digitRect(uint8_t digit) const {
        if (digit == 0) {
            return {static_cast<int16_t>(10 + kKeyW + 5),
                    static_cast<int16_t>(kGridTop + 3 * (kKeyH + 5)), kKeyW, kKeyH};
        }
        uint8_t index = digit - 1; // 0..8 para 1..9
        uint8_t col = index % 3;
        uint8_t row = index / 3;
        return {static_cast<int16_t>(10 + col * (kKeyW + 5)),
                static_cast<int16_t>(kGridTop + row * (kKeyH + 5)), kKeyW, kKeyH};
    }

    Rect backspaceRect() const {
        return {10, static_cast<int16_t>(kGridTop + 3 * (kKeyH + 5)), kKeyW, kKeyH};
    }

    Rect confirmRect() const {
        return {static_cast<int16_t>(10 + 2 * (kKeyW + 5)),
                static_cast<int16_t>(kGridTop + 3 * (kKeyH + 5)), kKeyW, kKeyH};
    }

    void appendDigit(uint8_t digit) {
        uint32_t next = static_cast<uint32_t>(inputValue_) * 10 + digit;
        if (next <= kMaxAddress) {
            inputValue_ = static_cast<uint16_t>(next);
            drawDisplayField();
        }
    }

    void drawDisplayField() {
        display_.drawRect(10, 40, 220, 40, Color::Black, true);
        display_.drawRect(10, 40, 220, 40, Color::White, false);
        display_.drawText(20, 52, "Direccion: " + String(inputValue_),
                           Color::Yellow, 2);
    }

    void drawKeypadMode() {
        display_.drawButton(kKeypadBackRect.x, kKeypadBackRect.y, kKeypadBackRect.w,
                             kKeypadBackRect.h, "<", Color::DarkGray, Color::White);
        drawDisplayField();

        for (uint8_t digit = 1; digit <= 9; ++digit) {
            Rect r = digitRect(digit);
            display_.drawButton(r.x, r.y, r.w, r.h, String(digit),
                                 Color::DarkGray, Color::White);
        }
        Rect zero = digitRect(0);
        display_.drawButton(zero.x, zero.y, zero.w, zero.h, "0",
                             Color::DarkGray, Color::White);

        Rect back = backspaceRect();
        display_.drawButton(back.x, back.y, back.w, back.h, "<-",
                             Color::Orange, Color::Black);

        Rect ok = confirmRect();
        display_.drawButton(ok.x, ok.y, ok.w, ok.h, "OK",
                             Color::Green, Color::Black);

        // Encoder: flecha volver, 0-9, borrar, OK (mismo orden que
        // onTouchKeypad() de abajo).
        uint8_t idx = 0;
        encoderItems_[idx++] = {kKeypadBackRect.x, kKeypadBackRect.y,
                                 kKeypadBackRect.w, kKeypadBackRect.h};
        for (uint8_t digit = 0; digit < 10; ++digit) {
            Rect r = digitRect(digit);
            encoderItems_[idx++] = {r.x, r.y, r.w, r.h};
        }
        encoderItems_[idx++] = {back.x, back.y, back.w, back.h};
        encoderItems_[idx++] = {ok.x, ok.y, ok.w, ok.h};
        menu_.setItems(encoderItems_, idx);
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void onTouchKeypad(const TouchPoint& point) {
        if (hitTest(point, kKeypadBackRect)) {
            if (recentCount_ > 0) {
                mode_ = Mode::List;
                drawCurrentMode();
            } else if (onBack_) {
                onBack_();
            }
            return;
        }
        for (uint8_t i = 0; i < 10; ++i) {
            if (hitTest(point, digitRect(i))) {
                appendDigit(i);
                return;
            }
        }
        if (hitTest(point, backspaceRect())) {
            inputValue_ /= 10;
            drawDisplayField();
            return;
        }
        if (hitTest(point, confirmRect())) {
            uint16_t address = (inputValue_ == 0) ? 3 : inputValue_; // fallback razonable
            if (onConfirm_) onConfirm_(address);
        }
    }

    IDisplay& display_;
    ISettingsStore& settings_;
    ConfirmCallback onConfirm_;
    NavigateCallback onBack_;
    uint16_t inputValue_;

    Mode mode_ = Mode::Keypad;
    uint16_t recents_[ISettingsStore::kMaxRecentLocos];
    uint8_t recentCount_ = 0;

    EncoderMenu menu_;
    // Cota: el modo List tiene como mucho kMaxRecentLocos+2 items; el
    // modo Keypad tiene fijo 1(volver)+10(digitos)+1(borrar)+1(ok)=13.
    // Se usa el mayor de los dos para dimensionar un unico array.
    static constexpr uint8_t kMaxEncoderItems =
        (ISettingsStore::kMaxRecentLocos + 2 > 13) ? ISettingsStore::kMaxRecentLocos + 2 : 13;
    EncoderMenu::Item encoderItems_[kMaxEncoderItems];
};
