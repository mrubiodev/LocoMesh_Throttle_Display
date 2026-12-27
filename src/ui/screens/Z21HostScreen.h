#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ICommandStationClient.h"
#include "../EncoderMenu.h"

// ============================================================================
// Z21HostScreen
//
// Teclado numerico (0-9, ".", borrar, confirmar) para introducir la IP de
// la central Z21 (o de un simulador, p.ej. DCC-EX en modo Z21 corriendo en
// un PC de la misma red, cuya IP puede cambiar entre sesiones de pruebas).
//
// Deliberadamente MAS SIMPLE que WifiKeyboardScreen (QWERTY completo): una
// IPv4 solo necesita digitos y puntos, un teclado de 12 teclas (estilo
// telefono, mismo patron que LocoSelectScreen) es mas comodo de tocar que
// forzar el uso del teclado alfanumerico completo para esto.
//
// Solo construye el texto y valida el formato (4 octetos 0-255 separados
// por puntos); no toca ICommandStationClient ni ISettingsStore
// directamente -- al confirmar invoca onConfirm_(ip) y es main.cpp quien
// decide llamar a ICommandStationClient::setHost() y persistir con
// ISettingsStore (mismo patron de bajo acoplamiento que el resto de
// pantallas de Ajustes).
// ============================================================================
class Z21HostScreen : public IScreen {
public:
    using ConfirmCallback = std::function<void(const String& ip)>;
    using NavigateCallback = std::function<void()>;

    Z21HostScreen(IDisplay& display, ICommandStationClient& station,
                   ConfirmCallback onConfirm, NavigateCallback onCancel)
        : display_(display), station_(station), onConfirm_(onConfirm),
          onCancel_(onCancel) {}

    void onEnter() override {
        ip_ = station_.hostIp(); // parte de la IP actual, para editarla o borrarla
        errorMessage_ = "";
        display_.clear(Color::Black);
        display_.drawText(10, 10, "Central Z21 (IP)", Color::White, 1);
        display_.drawText(10, 22, "Puerto fijo: " + String(station_.hostPort()),
                           Color::DarkGray, 1);
        drawField();
        drawKeypad();
        drawActionButtons();

        // Encoder: mismo orden que onTouch() (digitos 0-9, punto,
        // borrar, cancelar, guardar).
        for (uint8_t i = 0; i < 10; ++i) {
            Rect r = digitRect(i);
            encoderItems_[i] = {r.x, r.y, r.w, r.h};
        }
        Rect dot = dotRect();
        encoderItems_[10] = {dot.x, dot.y, dot.w, dot.h};
        Rect back = backspaceRect();
        encoderItems_[11] = {back.x, back.y, back.w, back.h};
        encoderItems_[12] = {kCancelRect.x, kCancelRect.y, kCancelRect.w, kCancelRect.h};
        encoderItems_[13] = {kConfirmRect.x, kConfirmRect.y, kConfirmRect.w, kConfirmRect.h};
        menu_.setItems(encoderItems_, 14);
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        for (uint8_t i = 0; i < 10; ++i) {
            if (hitTest(point, digitRect(i))) {
                appendChar('0' + i);
                return;
            }
        }
        if (hitTest(point, dotRect())) {
            appendChar('.');
            return;
        }
        if (hitTest(point, backspaceRect())) {
            if (ip_.length() > 0) {
                ip_.remove(ip_.length() - 1);
                errorMessage_ = "";
                drawField();
            }
            return;
        }
        if (hitTest(point, kCancelRect)) {
            if (onCancel_) onCancel_();
            return;
        }
        if (hitTest(point, kConfirmRect)) {
            if (isValidIPv4(ip_)) {
                if (onConfirm_) onConfirm_(ip_);
            } else {
                errorMessage_ = "IP invalida (formato a.b.c.d)";
                drawField();
            }
        }
    }

    const char* name() const override { return "Z21HostScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    struct Rect { int16_t x, y, w, h; };
    static constexpr int16_t kKeyW = 70;
    static constexpr int16_t kKeyH = 38;   // reducido de 42 para que quepa la fila Cancelar/Guardar sin solapar
    static constexpr int16_t kGap = 4;     // reducido de 5, mismo motivo
    static constexpr int16_t kGridTop = 105;
    static constexpr uint8_t kMaxIpLength = 15; // "255.255.255.255"

    // Fila propia DEBAJO de las 4 filas del teclado (0-9/./borrar), no la
    // ultima fila del propio teclado (a diferencia de LocoSelectScreen,
    // que reutiliza su ultima fila para OK/borrar y no tiene este
    // problema): y = kGridTop + 4*(kKeyH+kGap), calculado a mano aqui
    // (no via una 5a "fila" generica) porque son solo estos dos botones,
    // mas anchos que una tecla normal.
    static constexpr Rect kCancelRect  = {10, 273, 105, kKeyH};
    static constexpr Rect kConfirmRect = {125, 273, 105, kKeyH};

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    // Mismo layout telefonico que LocoSelectScreen: 1 2 3 / 4 5 6 / 7 8 9 / . 0 <-
    Rect digitRect(uint8_t digit) const {
        if (digit == 0) {
            return {static_cast<int16_t>(10 + kKeyW + kGap),
                    static_cast<int16_t>(kGridTop + 3 * (kKeyH + kGap)), kKeyW, kKeyH};
        }
        uint8_t index = digit - 1;
        uint8_t col = index % 3;
        uint8_t row = index / 3;
        return {static_cast<int16_t>(10 + col * (kKeyW + kGap)),
                static_cast<int16_t>(kGridTop + row * (kKeyH + kGap)), kKeyW, kKeyH};
    }

    Rect dotRect() const {
        return {10, static_cast<int16_t>(kGridTop + 3 * (kKeyH + kGap)), kKeyW, kKeyH};
    }

    Rect backspaceRect() const {
        return {static_cast<int16_t>(10 + 2 * (kKeyW + kGap)),
                static_cast<int16_t>(kGridTop + 3 * (kKeyH + kGap)), kKeyW, kKeyH};
    }

    void appendChar(char c) {
        if (static_cast<uint8_t>(ip_.length()) < kMaxIpLength) {
            ip_ += c;
            errorMessage_ = "";
            drawField();
        }
    }

    // Valida "a.b.c.d" con 4 octetos 0-255, sin grupos vacios ni caracteres
    // extra. Suficiente para detectar errores de tecleo antes de mandarlo
    // a ICommandStationClient::setHost() -- no pretende ser un parser RFC
    // completo (no hace falta: solo lo escribe el propio usuario aqui).
    static bool isValidIPv4(const String& value) {
        uint8_t octetCount = 0;
        int start = 0;
        for (int i = 0; i <= static_cast<int>(value.length()); ++i) {
            bool atEnd = i == static_cast<int>(value.length());
            if (atEnd || value[i] == '.') {
                int groupLen = i - start;
                if (groupLen == 0 || groupLen > 3) return false;
                int octetValue = value.substring(start, i).toInt();
                // toInt() devuelve 0 tanto para "0" como para texto no
                // numerico: se descarta el segundo caso comprobando que
                // todos los caracteres del grupo sean digitos.
                for (int j = start; j < i; ++j) {
                    if (!isDigit(value[j])) return false;
                }
                if (octetValue < 0 || octetValue > 255) return false;
                ++octetCount;
                start = i + 1;
                if (!atEnd && octetCount > 4) return false;
            }
        }
        return octetCount == 4;
    }

    void drawField() {
        display_.drawRect(10, 40, 220, 40, Color::Black, true);
        display_.drawRect(10, 40, 220, 40, Color::White, false);
        display_.drawText(20, 52, ip_.length() > 0 ? ip_ : "(vacio)", Color::Yellow, 2);

        display_.drawRect(0, 85, display_.width(), 16, Color::Black, true);
        if (errorMessage_.length() > 0) {
            display_.drawText(10, 87, errorMessage_, Color::Red, 1);
        }
    }

    void drawKeypad() {
        for (uint8_t digit = 1; digit <= 9; ++digit) {
            Rect r = digitRect(digit);
            display_.drawButton(r.x, r.y, r.w, r.h, String(digit),
                                 Color::DarkGray, Color::White);
        }
        Rect zero = digitRect(0);
        display_.drawButton(zero.x, zero.y, zero.w, zero.h, "0",
                             Color::DarkGray, Color::White);

        Rect dot = dotRect();
        display_.drawButton(dot.x, dot.y, dot.w, dot.h, ".",
                             Color::DarkGray, Color::White);

        Rect back = backspaceRect();
        display_.drawButton(back.x, back.y, back.w, back.h, "<-",
                             Color::Orange, Color::Black);
    }

    void drawActionButtons() {
        display_.drawButton(kCancelRect.x, kCancelRect.y, kCancelRect.w,
                             kCancelRect.h, "Cancelar", Color::DarkGray, Color::White);
        display_.drawButton(kConfirmRect.x, kConfirmRect.y, kConfirmRect.w,
                             kConfirmRect.h, "Guardar", Color::Green, Color::Black);
    }

    IDisplay& display_;
    ICommandStationClient& station_;
    ConfirmCallback onConfirm_;
    NavigateCallback onCancel_;
    String ip_;
    String errorMessage_;
    EncoderMenu menu_;
    EncoderMenu::Item encoderItems_[14]; // 0-9, punto, borrar, cancelar, guardar
};
