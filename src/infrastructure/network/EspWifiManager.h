#pragma once

#include <ESP8266WiFi.h>
#include "../../core/IWifiManager.h"

// ============================================================================
// EspWifiManager
//
// Unica clase del proyecto que toca ESP8266WiFi directamente para gestion
// del ciclo de vida de la conexion y del Access Point del portal cautivo.
// El resto del codigo (WifiConnectionManager, pantallas, main.cpp) trabaja
// contra IWifiManager.
//
// NO BLOQUEA: beginConnect()/startAccessPoint() disparan la operacion y
// vuelven de inmediato; WiFi.begin() y WiFi.softAP() ya son asincronos a
// nivel de hardware en el ESP8266 (el propio chip gestiona la asociacion
// en segundo plano), asi que no hace falta ningun bucle con delay() como
// en versiones anteriores de esta clase.
//
// Modo AP+STA combinado: al arrancar el AP se usa WIFI_AP_STA (no
// WIFI_AP puro) para poder seguir intentando conectar como estacion (o
// escanear redes) mientras el portal cautivo esta activo. Esto permite
// que una red anadida desde el propio portal se conecte en segundo plano
// sin tener que apagar el AP primero.
// ============================================================================
class EspWifiManager : public IWifiManager {
public:
    bool begin() override {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        return true;
    }

    uint8_t scanNetworks(WifiNetwork* results, uint8_t maxResults) override {
        // BLOQUEANTE: puede tardar varios segundos. El llamador (p.ej.
        // WifiListScreen::onEnter, o EspCaptivePortal::handleScan) debe
        // pintar/servir un mensaje de progreso antes de invocar esto.
        int found = WiFi.scanNetworks();
        if (found <= 0) {
            return 0;
        }

        uint8_t count = static_cast<uint8_t>(found > maxResults ? maxResults : found);
        for (uint8_t i = 0; i < count; ++i) {
            results[i].ssid = WiFi.SSID(i);
            results[i].rssi = WiFi.RSSI(i);
            results[i].encrypted = WiFi.encryptionType(i) != ENC_TYPE_NONE;
        }

        // Orden simple por intensidad de senal (RSSI descendente). N es
        // pequeno (maxResults tipico ~5-8), O(n^2) es mas que suficiente.
        for (uint8_t i = 1; i < count; ++i) {
            WifiNetwork key = results[i];
            int8_t j = static_cast<int8_t>(i) - 1;
            while (j >= 0 && results[j].rssi < key.rssi) {
                results[j + 1] = results[j];
                --j;
            }
            results[j + 1] = key;
        }

        WiFi.scanDelete(); // libera la memoria interna del resultado del scan
        return count;
    }

    void beginConnect(const String& ssid, const String& password) override {
        // Si el AP esta activo, se mantiene (AP_STA); si no, modo estacion
        // puro. Nunca se apaga el AP aqui: eso lo decide
        // WifiConnectionManager cuando la conexion se confirma.
        WiFi.mode(isApActive() ? WIFI_AP_STA : WIFI_STA);
        WiFi.disconnect(); // limpia cualquier intento/asociacion previa
        if (password.length() > 0) {
            WiFi.begin(ssid.c_str(), password.c_str());
        } else {
            WiFi.begin(ssid.c_str()); // red abierta, sin password
        }
        // Sin delay ni bucle de espera: WiFi.status() ira cambiando solo
        // en las siguientes llamadas a isConnected(), atendido por el
        // propio stack WiFi del ESP8266 en segundo plano.
    }

    void disconnect() override { WiFi.disconnect(); }

    bool isConnected() const override { return WiFi.status() == WL_CONNECTED; }

    String currentSsid() const override {
        return isConnected() ? WiFi.SSID() : String("");
    }

    String localIp() const override {
        return isConnected() ? WiFi.localIP().toString() : String("");
    }

    bool startAccessPoint(const String& ssid, const String& password) override {
        WiFi.mode(WIFI_AP_STA); // combinado: el portal no bloquea reintentos de estacion
        bool ok = password.length() > 0 ? WiFi.softAP(ssid.c_str(), password.c_str())
                                         : WiFi.softAP(ssid.c_str());
        apActive_ = ok;
        return ok;
    }

    void stopAccessPoint() override {
        WiFi.softAPdisconnect(true);
        apActive_ = false;
        // Vuelve a modo estacion puro si no hace falta seguir combinando.
        WiFi.mode(WIFI_STA);
    }

    bool isApActive() const override { return apActive_; }

    String apIp() const override {
        return apActive_ ? WiFi.softAPIP().toString() : String("");
    }

private:
    bool apActive_ = false;
};
