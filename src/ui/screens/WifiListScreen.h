#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/IWifiManager.h"
#include "../EncoderMenu.h"

// ============================================================================
// WifiListScreen
//
// Escanea redes WiFi visibles y las lista para que el usuario elija una.
// El escaneo (IWifiManager::scanNetworks) es bloqueante, por eso onEnter()
// primero pinta "Escaneando..." y solo despues llama al escaneo: el usuario
// ve el mensaje mientras la llamada bloquea el hilo principal unos segundos.
//
// No conecta nada por si misma: al tocar una red, delega en onNetworkChosen
// (inyectado desde main.cpp) para que sea la raiz de composicion quien
// decida navegar a WifiKeyboardScreen a pedir la contrasena. Misma
// filosofia de bajo acoplamiento que LocoSelectScreen con onConfirm.
// ============================================================================
class WifiListScreen : public IScreen {
public:
    using ChosenCallback = std::function<void(const String& ssid, bool encrypted)>;
    using NavigateCallback = std::function<void()>;

    WifiListScreen(IDisplay& display, IWifiManager& wifi,
                    ChosenCallback onNetworkChosen, NavigateCallback onBack)
        : display_(display), wifi_(wifi), onNetworkChosen_(onNetworkChosen),
          onBack_(onBack), networkCount_(0) {}

    void onEnter() override {
        display_.clear(Color::Black);
        display_.drawText(10, 10, "Redes WiFi", Color::White, 2);
        display_.drawText(10, 45, "Escaneando...", Color::Yellow, 1);

        networkCount_ = wifi_.scanNetworks(networks_, kMaxNetworks);

        display_.drawRect(0, 40, display_.width(), 20, Color::Black, true); // borra "Escaneando..."
        if (networkCount_ == 0) {
            display_.drawText(10, 45, "No se encontraron redes", Color::Red, 1);
        } else {
            for (uint8_t i = 0; i < networkCount_; ++i) drawRow(i);
        }
        drawBackButton();

        // Encoder: mismo orden que onTouch() (redes, luego Volver). Si
        // no hay redes (networkCount_==0) solo hay un item focuseable:
        // Volver.
        for (uint8_t i = 0; i < networkCount_; ++i) {
            Rect r = rowRect(i);
            encoderItems_[i] = {r.x, r.y, r.w, r.h};
        }
        Rect back = backRect();
        encoderItems_[networkCount_] = {back.x, back.y, back.w, back.h};
        menu_.setItems(encoderItems_, static_cast<uint8_t>(networkCount_ + 1));
        EncoderMenu::drawFocusFrame(display_, encoderItems_[0], true);
    }

    void update() override {}

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, backRect())) {
            if (onBack_) onBack_();
            return;
        }
        for (uint8_t i = 0; i < networkCount_; ++i) {
            if (hitTest(point, rowRect(i)) && onNetworkChosen_) {
                onNetworkChosen_(networks_[i].ssid, networks_[i].encrypted);
                return;
            }
        }
    }

    const char* name() const override { return "WifiListScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    struct Rect { int16_t x, y, w, h; };
    static constexpr uint8_t kMaxNetworks = 5;
    static constexpr int16_t kRowH = 32;
    static constexpr int16_t kRowGap = 4;
    static constexpr int16_t kTop = 45;

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    Rect rowRect(uint8_t index) const {
        return {10, static_cast<int16_t>(kTop + index * (kRowH + kRowGap)), 220, kRowH};
    }

    Rect backRect() const { return {10, 270, 220, 40}; }

    void drawRow(uint8_t index) {
        Rect r = rowRect(index);
        const WifiNetwork& net = networks_[index];
        String label = net.ssid + (net.encrypted ? " (protegida)" : " (abierta)");
        display_.drawButton(r.x, r.y, r.w, r.h, label,
                             net.encrypted ? Color::Blue : Color::Green, Color::White);
    }

    void drawBackButton() {
        Rect r = backRect();
        display_.drawButton(r.x, r.y, r.w, r.h, "Volver", Color::DarkGray, Color::White);
    }

    IDisplay& display_;
    IWifiManager& wifi_;
    ChosenCallback onNetworkChosen_;
    NavigateCallback onBack_;
    WifiNetwork networks_[kMaxNetworks];
    uint8_t networkCount_;
    EncoderMenu menu_;
    EncoderMenu::Item encoderItems_[kMaxNetworks + 1]; // redes + Volver
};
