#pragma once

#include <functional>
#include "../../core/IScreen.h"
#include "../../core/IDisplay.h"
#include "../../core/ICommandStationClient.h"
#include "../../app/WifiConnectionManager.h"
#include "../EncoderMenu.h"

// ============================================================================
// SettingsScreen
//
// Menu de ajustes: acceso a la configuracion WiFi, calibracion de touch y
// direccion de la central Z21. Solo pinta y reenvia toques (SRP); no
// conoce LittleFS, XPT2046 ni ESP8266WiFi -- solo WifiConnectionManager
// (estado de red), ICommandStationClient (IP de la central, solo lectura
// aqui) y callbacks de navegacion inyectados desde main.cpp, igual que el
// resto de pantallas.
// ============================================================================
class SettingsScreen : public IScreen {
public:
    using NavigateCallback = std::function<void()>;

    SettingsScreen(IDisplay& display, WifiConnectionManager& wifi,
                    ICommandStationClient& station,
                    NavigateCallback onOpenWifi,
                    NavigateCallback onOpenTouchCalibration,
                    NavigateCallback onOpenZ21Host,
                    NavigateCallback onBack)
        : display_(display), wifi_(wifi), station_(station),
          onOpenWifi_(onOpenWifi), onOpenTouchCalibration_(onOpenTouchCalibration),
          onOpenZ21Host_(onOpenZ21Host), onBack_(onBack) {}

    void onEnter() override {
        display_.clear(Color::Black);
        display_.drawText(10, 10, "Ajustes", Color::White, 2);
        drawWifiRow();
        drawCalibrationRow();
        drawZ21HostRow();
        drawBackButton();

        // Encoder: mismo orden que onTouch() de abajo (arriba-abajo).
        static constexpr EncoderMenu::Item kItems[] = {
            {kRowWifi.x, kRowWifi.y, kRowWifi.w, kRowWifi.h},
            {kRowCalibration.x, kRowCalibration.y, kRowCalibration.w, kRowCalibration.h},
            {kRowZ21Host.x, kRowZ21Host.y, kRowZ21Host.w, kRowZ21Host.h},
            {kRowBack.x, kRowBack.y, kRowBack.w, kRowBack.h},
        };
        menu_.setItems(kItems, 4);
        EncoderMenu::drawFocusFrame(display_, kItems[0], true);
    }

    // El estado WiFi (SSID/IP/modo AP) puede cambiar mientras esta
    // pantalla esta visible (p.ej. una red guardada tarda unos segundos
    // en conectar, o se cae la conexion). Se comprueba en cada ciclo y
    // solo se repinta la fila si el texto mostrado ha cambiado, mismo
    // criterio anti-parpadeo que StatusBar.
    void update() override {
        String current = wifi_.statusText();
        if (current != lastWifiLabel_) {
            drawWifiRow();
        }
    }

    void onTouch(const TouchPoint& point) override {
        if (hitTest(point, kRowWifi) && onOpenWifi_) {
            onOpenWifi_();
        } else if (hitTest(point, kRowCalibration) && onOpenTouchCalibration_) {
            onOpenTouchCalibration_();
        } else if (hitTest(point, kRowZ21Host) && onOpenZ21Host_) {
            onOpenZ21Host_();
        } else if (hitTest(point, kRowBack) && onBack_) {
            onBack_();
        }
    }

    const char* name() const override { return "SettingsScreen"; }

    void onEncoderRotate(int16_t steps) override {
        const EncoderMenu::Item* previous = menu_.current();
        if (previous) EncoderMenu::drawFocusFrame(display_, *previous, false);
        const EncoderMenu::Item* now = menu_.move(steps);
        if (now) EncoderMenu::drawFocusFrame(display_, *now, true);
    }

    void onEncoderButton() override { onTouch(menu_.confirmFocused()); }

private:
    struct Rect { int16_t x, y, w, h; };
    static constexpr Rect kRowWifi        = {10, 60, 220, 40};
    static constexpr Rect kRowCalibration = {10, 108, 220, 40};
    static constexpr Rect kRowZ21Host     = {10, 156, 220, 40};
    static constexpr Rect kRowBack        = {10, 270, 220, 40};

    static bool hitTest(const TouchPoint& p, const Rect& r) {
        return p.x >= r.x && p.x <= (r.x + r.w) &&
               p.y >= r.y && p.y <= (r.y + r.h);
    }

    void drawWifiRow() {
        lastWifiLabel_ = wifi_.statusText();
        Color fill;
        switch (wifi_.mode()) {
            case WifiConnectionManager::Mode::Connected: fill = Color::Green; break;
            case WifiConnectionManager::Mode::Connecting: fill = Color::DarkGray; break;
            default: fill = Color::Orange; break; // ApPortal: invita a entrar y anadir una red
        }
        display_.drawButton(kRowWifi.x, kRowWifi.y, kRowWifi.w, kRowWifi.h,
                             lastWifiLabel_, fill, Color::Black);
    }

    void drawCalibrationRow() {
        display_.drawButton(kRowCalibration.x, kRowCalibration.y,
                             kRowCalibration.w, kRowCalibration.h,
                             "Calibrar pantalla", Color::Blue, Color::White);
    }

    void drawZ21HostRow() {
        String label = "Central Z21: " + station_.hostIp();
        display_.drawButton(kRowZ21Host.x, kRowZ21Host.y, kRowZ21Host.w,
                             kRowZ21Host.h, label,
                             station_.isConnected() ? Color::Green : Color::DarkGray,
                             Color::White);
    }

    void drawBackButton() {
        display_.drawButton(kRowBack.x, kRowBack.y, kRowBack.w, kRowBack.h,
                             "Volver", Color::DarkGray, Color::White);
    }

    IDisplay& display_;
    WifiConnectionManager& wifi_;
    ICommandStationClient& station_;
    NavigateCallback onOpenWifi_;
    NavigateCallback onOpenTouchCalibration_;
    NavigateCallback onOpenZ21Host_;
    NavigateCallback onBack_;
    String lastWifiLabel_;
    EncoderMenu menu_;
};
