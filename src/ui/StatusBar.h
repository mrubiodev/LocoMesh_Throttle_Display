#pragma once

#include "../core/IDisplay.h"
#include "../core/ICommandStationClient.h"
#include "../app/WifiConnectionManager.h"

// ============================================================================
// StatusBar
//
// NO es un IScreen: es un componente transversal que se pinta por encima de
// la pantalla activa, en una franja fija arriba a la derecha (ver
// kWifiChip/kZ21Chip). Cada IScreen reserva ese hueco en su propio layout
// (no dibuja nada ahi) en vez de que StatusBar conozca las pantallas, para
// no romper el Open/Closed Principle de ScreenManager (AGENT.md #2): anadir
// una pantalla nueva no requiere tocar StatusBar ni ScreenManager.
//
// Deliberadamente "pequena": el chip de WiFi solo codifica el ESTADO
// (color) + una letra, no el detalle (SSID/IP) -- eso ya lo muestra
// SettingsScreen (WifiConnectionManager::statusText()), un toque de
// distancia. Meter una IP completa (hasta 15 caracteres) en una franja de
// unos 30px habria obligado a recortar el boton "Loco #N (cambiar)" de
// ThrottleScreen o a reflowar TODAS las pantallas hacia abajo; se opto por
// mantener el resto de la UI intacta.
//
// La raiz de composicion (main.cpp) es quien llama a update() en cada
// iteracion de loop(), justo despues de wifiConnectionManager.update(), y
// a forceRedraw() cada vez que cambia de pantalla (porque IScreen::onEnter()
// hace display_.clear(), que borraria los chips si no se repintan).
// EXCEPCION: mientras TouchCalibrationScreen esta activa, main.cpp NO llama
// a update() (su diana de calibracion ocupa esa misma esquina).
//
// Solo redibuja un chip cuando su estado cambia (o tras forceRedraw), para
// no saturar el bus SPI con escrituras identicas en cada iteracion del loop.
// ============================================================================
class StatusBar {
public:
    struct Rect { int16_t x, y, w, h; };
    static constexpr Rect kWifiChip = {168, 2, 32, 13};
    static constexpr Rect kZ21Chip  = {204, 2, 32, 13};

    StatusBar(IDisplay& display, WifiConnectionManager& wifi,
              ICommandStationClient& station)
        : display_(display), wifi_(wifi), station_(station), dirty_(true) {}

    // Fuerza que la siguiente llamada a update() repinte ambos chips
    // aunque el estado de conexion no haya cambiado. Debe llamarse tras
    // cualquier IScreen::onEnter() que borre la pantalla completa.
    void forceRedraw() { dirty_ = true; }

    void update() {
        WifiConnectionManager::Mode wifiMode = wifi_.mode();
        if (dirty_ || wifiMode != lastWifiMode_) {
            drawWifiChip(wifiMode);
            lastWifiMode_ = wifiMode;
        }

        bool z21On = station_.isConnected();
        if (dirty_ || z21On != lastZ21On_) {
            drawChip(kZ21Chip, "Z", z21On ? Color::Green : Color::Red);
            lastZ21On_ = z21On;
        }
        dirty_ = false;
    }

private:
    void drawWifiChip(WifiConnectionManager::Mode mode) {
        switch (mode) {
            case WifiConnectionManager::Mode::Connected:
                drawChip(kWifiChip, "W", Color::Green);
                break;
            case WifiConnectionManager::Mode::Connecting:
                drawChip(kWifiChip, "W", Color::Yellow);
                break;
            case WifiConnectionManager::Mode::ApPortal:
                drawChip(kWifiChip, "AP", Color::Orange);
                break;
        }
    }

    void drawChip(const Rect& r, const char* label, Color fill) {
        display_.drawButton(r.x, r.y, r.w, r.h, label, fill, Color::Black);
    }

    IDisplay& display_;
    WifiConnectionManager& wifi_;
    ICommandStationClient& station_;
    bool dirty_;
    WifiConnectionManager::Mode lastWifiMode_ = WifiConnectionManager::Mode::Connecting;
    bool lastZ21On_ = false;
};
