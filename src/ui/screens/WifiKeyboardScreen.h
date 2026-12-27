#pragma once

#include <functional>
#include <ctype.h>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../EncoderMenu.h"

// ============================================================================
// WifiKeyboardScreen
//
// Teclado en pantalla para introducir la contrasena de la red WiFi elegida
// en WifiListScreen. Dos modos (letras / simbolos-numeros) conmutables con
// una tecla, mayus/minus con Shift. No conoce IWifiManager ni ISettingsStore:
// al confirmar solo invoca onConfirm_(ssid, password) y es la raiz de
// composicion (main.cpp) quien decide conectar y persistir (mismo patron de
// bajo acoplamiento que LocoSelectScreen::onConfirm).
// ============================================================================
class WifiKeyboardScreen : public IScreen {
public:
    using ConfirmCallback = std::function<void(const String& ssid, const String& password)>;
    using NavigateCallback = std::function<void()>;

    WifiKeyboardScreen(IDisplay& display, ConfirmCallback onConfirm,
                        NavigateCallback onCancel)
        : display_(display), onConfirm_(onConfirm), onCancel_(onCancel) {}

    // Debe llamarse desde main.cpp justo antes de navegar a esta pantalla,
    // para indicarle a que red se va a conectar. No es parte de IScreen
    // porque es un dato de entrada especifico de este flujo (igual que
    // ThrottleScreen::refreshFromStation es un metodo publico adicional
    // fuera del contrato IScreen).
    void setTargetNetwork(const String& ssid, bool encrypted) {
        ssid_ = ssid;
        targetEncrypted_ = encrypted;
    }

    void onEnter() override {
        password_ = "";
        shift_ = false;
        mode_ = Mode::Letters;
        display_.clear(Color::Black);
        drawHeader();
        drawPasswordField();
        drawKeyboard();
        rebuildEncoderItems();
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, kBackRect)) {
            if (onCancel_) onCancel_();
            return;
        }
        if (hitTest(point, kConfirmRect)) {
            if (onConfirm_) onConfirm_(ssid_, password_);
            return;
        }
        if (hitTest(point, kSpaceRect)) {
            appendChar(' ');
            return;
        }
        if (hitTest(point, kModeToggleRect)) {
            mode_ = (mode_ == Mode::Letters) ? Mode::Symbols : Mode::Letters;
            shift_ = false;
            drawKeyboard();
            // El conjunto de teclas cambia con el modo (letras vs
            // simbolos): hay que reconstruir el array de items del
            // encoder, no solo redibujar.
            rebuildEncoderItems();
            EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
            return;
        }

        if (mode_ == Mode::Letters) {
            onTouchLettersMode(point);
        } else {
            onTouchSymbolsMode(point);
        }
    }

    const char* name() const override { return "WifiKeyboardScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    enum class Mode { Letters, Symbols };
    struct Rect { int16_t x, y, w, h; };

    // --- Geometria fija del teclado (calculada para encajar en una
    // pantalla de 240x320, ver docs/03-pinout-y-calibracion.md
    // para el tamano de pantalla). ---
    static constexpr int16_t kKeyW = 21;
    static constexpr int16_t kKeyH = 30;
    static constexpr int16_t kRow1Y = 68;
    static constexpr int16_t kRow2Y = 104;
    static constexpr int16_t kRow3Y = 140;
    static constexpr int16_t kRow4Y = 176;

    static constexpr Rect kBackRect    = {5, 5, 28, 22};
    static constexpr Rect kConfirmRect = {172, kRow4Y, 54, kKeyH};
    static constexpr Rect kSpaceRect   = {60, kRow4Y, 110, kKeyH};
    static constexpr Rect kModeToggleRect = {14, kRow4Y, 44, kKeyH};

    // Fila 1: 10 teclas, misma geometria en ambos modos (solo cambia el
    // caracter mostrado/insertado).
    static constexpr Rect kRow1Rects[10] = {
        {6, kRow1Y, kKeyW, kKeyH},   {29, kRow1Y, kKeyW, kKeyH},
        {52, kRow1Y, kKeyW, kKeyH},  {75, kRow1Y, kKeyW, kKeyH},
        {98, kRow1Y, kKeyW, kKeyH},  {121, kRow1Y, kKeyW, kKeyH},
        {144, kRow1Y, kKeyW, kKeyH}, {167, kRow1Y, kKeyW, kKeyH},
        {190, kRow1Y, kKeyW, kKeyH}, {213, kRow1Y, kKeyW, kKeyH},
    };
    static constexpr char kRow1Letters[10] = {'q','w','e','r','t','y','u','i','o','p'};
    static constexpr char kRow1Symbols[10] = {'1','2','3','4','5','6','7','8','9','0'};

    // Fila 2 en modo letras: 9 teclas centradas ("asdfghjkl").
    static constexpr Rect kRow2LettersRects[9] = {
        {17, kRow2Y, kKeyW, kKeyH},  {40, kRow2Y, kKeyW, kKeyH},
        {63, kRow2Y, kKeyW, kKeyH},  {86, kRow2Y, kKeyW, kKeyH},
        {109, kRow2Y, kKeyW, kKeyH}, {132, kRow2Y, kKeyW, kKeyH},
        {155, kRow2Y, kKeyW, kKeyH}, {178, kRow2Y, kKeyW, kKeyH},
        {201, kRow2Y, kKeyW, kKeyH},
    };
    static constexpr char kRow2Letters[9] = {'a','s','d','f','g','h','j','k','l'};

    // Fila 2 en modo simbolos: 10 teclas, misma geometria que la fila 1.
    static constexpr Rect kRow2SymbolsRects[10] = {
        {6, kRow2Y, kKeyW, kKeyH},   {29, kRow2Y, kKeyW, kKeyH},
        {52, kRow2Y, kKeyW, kKeyH},  {75, kRow2Y, kKeyW, kKeyH},
        {98, kRow2Y, kKeyW, kKeyH},  {121, kRow2Y, kKeyW, kKeyH},
        {144, kRow2Y, kKeyW, kKeyH}, {167, kRow2Y, kKeyW, kKeyH},
        {190, kRow2Y, kKeyW, kKeyH}, {213, kRow2Y, kKeyW, kKeyH},
    };
    static constexpr char kRow2Symbols[10] = {'-','_','.',',','@','!','?',':',';','/'};

    // Fila 3 en modo letras: Shift + 7 teclas ("zxcvbnm") + Backspace.
    static constexpr Rect kShiftRect = {6, kRow3Y, 32, kKeyH};
    static constexpr Rect kRow3LettersRects[7] = {
        {40, kRow3Y, kKeyW, kKeyH},  {63, kRow3Y, kKeyW, kKeyH},
        {86, kRow3Y, kKeyW, kKeyH},  {109, kRow3Y, kKeyW, kKeyH},
        {132, kRow3Y, kKeyW, kKeyH}, {155, kRow3Y, kKeyW, kKeyH},
        {178, kRow3Y, kKeyW, kKeyH},
    };
    static constexpr char kRow3Letters[7] = {'z','x','c','v','b','n','m'};
    static constexpr Rect kBackspaceLettersRect = {201, kRow3Y, 32, kKeyH};

    // Fila 3 en modo simbolos: solo Backspace, centrado.
    static constexpr Rect kBackspaceSymbolsRect = {90, kRow3Y, 60, kKeyH};

    static constexpr uint8_t kMaxPasswordLength = 64; // limite WPA2, ver LittleFsSettingsStore
    static constexpr uint8_t kMaxVisibleMask = 18;     // '*' visibles en el campo (tamano 2)

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    char applyShift(char c) const {
        return shift_ ? static_cast<char>(toupper(c)) : c;
    }

    void appendChar(char c) {
        if (static_cast<uint8_t>(password_.length()) < kMaxPasswordLength) {
            password_ += c;
            drawPasswordField();
        }
    }

    void backspace() {
        if (password_.length() > 0) {
            password_.remove(password_.length() - 1);
            drawPasswordField();
        }
    }

    void onTouchLettersMode(const TouchPoint& point) {
        if (hitTest(point, kShiftRect)) {
            shift_ = !shift_;
            drawKeyboard();
            return;
        }
        if (hitTest(point, kBackspaceLettersRect)) {
            backspace();
            return;
        }
        for (uint8_t i = 0; i < 10; ++i) {
            if (hitTest(point, kRow1Rects[i])) {
                appendChar(applyShift(kRow1Letters[i]));
                return;
            }
        }
        for (uint8_t i = 0; i < 9; ++i) {
            if (hitTest(point, kRow2LettersRects[i])) {
                appendChar(applyShift(kRow2Letters[i]));
                return;
            }
        }
        for (uint8_t i = 0; i < 7; ++i) {
            if (hitTest(point, kRow3LettersRects[i])) {
                appendChar(applyShift(kRow3Letters[i]));
                return;
            }
        }
    }

    void onTouchSymbolsMode(const TouchPoint& point) {
        if (hitTest(point, kBackspaceSymbolsRect)) {
            backspace();
            return;
        }
        for (uint8_t i = 0; i < 10; ++i) {
            if (hitTest(point, kRow1Rects[i])) {
                appendChar(kRow1Symbols[i]);
                return;
            }
        }
        for (uint8_t i = 0; i < 10; ++i) {
            if (hitTest(point, kRow2SymbolsRects[i])) {
                appendChar(kRow2Symbols[i]);
                return;
            }
        }
    }

    void drawHeader() {
        display_.drawButton(kBackRect.x, kBackRect.y, kBackRect.w, kBackRect.h,
                             "<", Color::DarkGray, Color::White);
        display_.drawText(38, 10, "Red: " + ssid_, Color::White, 1);
        if (!targetEncrypted_) {
            display_.drawText(38, 22, "(abierta, sin contrasena)", Color::Yellow, 1);
        }
    }

    void drawPasswordField() {
        display_.drawRect(10, 30, 220, 26, Color::Black, true);
        display_.drawRect(10, 30, 220, 26, Color::White, false);
        String masked;
        uint8_t visibleLen = static_cast<uint8_t>(password_.length()) < kMaxVisibleMask
                                  ? static_cast<uint8_t>(password_.length())
                                  : kMaxVisibleMask;
        for (uint8_t i = 0; i < visibleLen; ++i) masked += '*';
        if (password_.length() > kMaxVisibleMask) masked += ">";
        display_.drawText(16, 36, masked, Color::Yellow, 2);
    }

    void drawKeyboard() {
        // Borra solo la zona del teclado (evita parpadeo del resto).
        display_.drawRect(0, kRow1Y - 4, display_.width(),
                           (kRow4Y + kKeyH) - (kRow1Y - 4), Color::Black, true);

        if (mode_ == Mode::Letters) {
            for (uint8_t i = 0; i < 10; ++i) drawKey(kRow1Rects[i], applyShift(kRow1Letters[i]));
            for (uint8_t i = 0; i < 9; ++i) drawKey(kRow2LettersRects[i], applyShift(kRow2Letters[i]));
            display_.drawButton(kShiftRect.x, kShiftRect.y, kShiftRect.w, kShiftRect.h,
                                 "MAY", shift_ ? Color::Orange : Color::DarkGray, Color::Black);
            for (uint8_t i = 0; i < 7; ++i) drawKey(kRow3LettersRects[i], applyShift(kRow3Letters[i]));
            display_.drawButton(kBackspaceLettersRect.x, kBackspaceLettersRect.y,
                                 kBackspaceLettersRect.w, kBackspaceLettersRect.h,
                                 "<-", Color::Orange, Color::Black);
        } else {
            for (uint8_t i = 0; i < 10; ++i) drawKey(kRow1Rects[i], kRow1Symbols[i]);
            for (uint8_t i = 0; i < 10; ++i) drawKey(kRow2SymbolsRects[i], kRow2Symbols[i]);
            display_.drawButton(kBackspaceSymbolsRect.x, kBackspaceSymbolsRect.y,
                                 kBackspaceSymbolsRect.w, kBackspaceSymbolsRect.h,
                                 "<-", Color::Orange, Color::Black);
        }

        display_.drawButton(kModeToggleRect.x, kModeToggleRect.y, kModeToggleRect.w,
                             kModeToggleRect.h, mode_ == Mode::Letters ? "123" : "ABC",
                             Color::DarkGray, Color::White);
        display_.drawButton(kSpaceRect.x, kSpaceRect.y, kSpaceRect.w, kSpaceRect.h,
                             "ESPACIO", Color::DarkGray, Color::White);
        display_.drawButton(kConfirmRect.x, kConfirmRect.y, kConfirmRect.w, kConfirmRect.h,
                             "OK", Color::Green, Color::Black);
    }

    void drawKey(const Rect& r, char label) {
        display_.drawButton(r.x, r.y, r.w, r.h, String(label), Color::DarkGray, Color::White);
    }

    // Mismo orden que los if/hitTest de onTouch()/onTouchLettersMode()/
    // onTouchSymbolsMode() (comunes primero, luego lo especifico del
    // modo actual). Se llama en onEnter() y cada vez que cambia mode_
    // (ver kModeToggleRect en onTouch()): el CONJUNTO de teclas visibles
    // cambia entre letras y simbolos, asi que el array no puede montarse
    // una sola vez.
    void rebuildEncoderItems() {
        uint8_t idx = 0;
        auto push = [this, &idx](const Rect& r) {
            encoderItems_[idx++] = {r.x, r.y, r.w, r.h};
        };
        push(kBackRect);
        push(kConfirmRect);
        push(kSpaceRect);
        push(kModeToggleRect);
        if (mode_ == Mode::Letters) {
            push(kShiftRect);
            push(kBackspaceLettersRect);
            for (uint8_t i = 0; i < 10; ++i) push(kRow1Rects[i]);
            for (uint8_t i = 0; i < 9; ++i) push(kRow2LettersRects[i]);
            for (uint8_t i = 0; i < 7; ++i) push(kRow3LettersRects[i]);
        } else {
            push(kBackspaceSymbolsRect);
            for (uint8_t i = 0; i < 10; ++i) push(kRow1Rects[i]);
            for (uint8_t i = 0; i < 10; ++i) push(kRow2SymbolsRects[i]);
        }
        menu_.setItems(encoderItems_, idx);
    }

    IDisplay& display_;
    ConfirmCallback onConfirm_;
    NavigateCallback onCancel_;

    String ssid_;
    bool targetEncrypted_ = true;
    String password_;
    bool shift_ = false;
    Mode mode_ = Mode::Letters;
    EncoderMenu menu_;
    // Cota: 4 comunes + hasta 28 de letras (shift+backspace+10+9+7) es el
    // caso mas grande de los dos modos.
    static constexpr uint8_t kMaxEncoderItems = 4 + 2 + 10 + 9 + 7;
    EncoderMenu::Item encoderItems_[kMaxEncoderItems];
};
