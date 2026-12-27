#pragma once

#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include "../../core/ICaptivePortal.h"
#include "../../core/IWifiManager.h"
#include "portal_html.h"

// ============================================================================
// EspCaptivePortal
//
// Unica clase del proyecto que toca DNSServer/ESP8266WebServer. Sirve el
// formulario de configuracion WiFi (HTML comprimido en portal_html.h,
// PROGMEM) y responde peticiones DNS con la IP del propio AP para que el
// movil detecte el portal cautivo automaticamente (tecnica estandar: se
// responde CUALQUIER dominio con la IP local, asi el sistema operativo
// abre el navegador solo).
//
// NO BLOQUEA: handleClient() solo atiende lo que ya esta pendiente
// (DNSServer::processNextRequest / ESP8266WebServer::handleClient son no
// bloqueantes), pensado para llamarse en cada iteracion de loop() sin
// introducir esperas.
//
// Necesita IWifiManager (no solo el HTML estatico) para poder responder
// GET /scan con las redes visibles reales.
// ============================================================================
class EspCaptivePortal : public ICaptivePortal {
public:
    explicit EspCaptivePortal(IWifiManager& wifi)
        : wifi_(wifi), server_(80) {}

    void begin(const String& apIp) override {
        apIp_ = apIp;
        IPAddress ip;
        ip.fromString(apIp);
        dnsServer_.start(kDnsPort, "*", ip); // "*" = responde cualquier dominio con 'ip'

        server_.on("/", HTTP_GET, [this]() { handleRoot(); });
        server_.on("/scan", HTTP_GET, [this]() { handleScan(); });
        server_.on("/save", HTTP_POST, [this]() { handleSave(); });
        server_.onNotFound([this]() { handleNotFound(); });
        server_.begin();
    }

    void stop() override {
        server_.close();
        dnsServer_.stop();
    }

    void handleClient() override {
        dnsServer_.processNextRequest();
        server_.handleClient();
    }

    void setOnCredentialsSubmitted(
        std::function<void(const String&, const String&)> callback) override {
        onCredentialsSubmitted_ = callback;
    }

private:
    static constexpr uint8_t kDnsPort = 53;
    static constexpr uint8_t kMaxScanResults = 10;

    void handleRoot() {
        // Se sirve el HTML gzip TAL CUAL desde flash (PROGMEM): el
        // navegador lo descomprime solo gracias a Content-Encoding.
        server_.sendHeader("Content-Encoding", "gzip");
        server_.send_P(200, "text/html", reinterpret_cast<PGM_P>(PORTAL_HTML_GZ),
                       PORTAL_HTML_GZ_LEN);
    }

    void handleScan() {
        WifiNetwork networks[kMaxScanResults];
        uint8_t count = wifi_.scanNetworks(networks, kMaxScanResults);

        String json = "[";
        for (uint8_t i = 0; i < count; ++i) {
            if (i > 0) json += ",";
            json += "{\"ssid\":\"" + jsonEscape(networks[i].ssid) + "\",";
            json += "\"rssi\":" + String(networks[i].rssi) + ",";
            json += "\"enc\":" + String(networks[i].encrypted ? "true" : "false") + "}";
        }
        json += "]";
        server_.send(200, "application/json", json);
    }

    void handleSave() {
        String ssid = server_.arg("ssid");
        String password = server_.arg("password");

        server_.send(200, "text/html",
                     "<!DOCTYPE html><html lang=\"es\"><body "
                     "style=\"font-family:sans-serif;background:#111;color:#eee;"
                     "padding:20px\"><h3>Guardado</h3><p>Intentando conectar a \"" +
                         htmlEscape(ssid) +
                         "\" en segundo plano. Puedes cerrar esta pagina; si falla, "
                         "el dispositivo seguira mostrando el portal para "
                         "reintentar.</p></body></html>");

        // El callback solo persiste/inicia la conexion (no bloquea, ver
        // contrato de ICaptivePortal::setOnCredentialsSubmitted).
        if (onCredentialsSubmitted_) {
            onCredentialsSubmitted_(ssid, password);
        }
    }

    // Cualquier otra ruta: redirige a "/" (truco estandar de portal
    // cautivo para que las paginas de deteccion de cada sistema operativo
    // -p.ej. /generate_204 en Android, /hotspot-detect.html en iOS-
    // terminen abriendo el formulario en vez de un error 404).
    void handleNotFound() {
        server_.sendHeader("Location", "http://" + apIp_ + "/", true);
        server_.send(302, "text/plain", "");
    }

    static String jsonEscape(const String& value) {
        String out;
        out.reserve(value.length());
        for (size_t i = 0; i < value.length(); ++i) {
            char c = value[i];
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
        return out;
    }

    static String htmlEscape(const String& value) {
        String out;
        out.reserve(value.length());
        for (size_t i = 0; i < value.length(); ++i) {
            char c = value[i];
            if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else if (c == '&') out += "&amp;";
            else out += c;
        }
        return out;
    }

    IWifiManager& wifi_;
    DNSServer dnsServer_;
    ESP8266WebServer server_;
    String apIp_;
    std::function<void(const String&, const String&)> onCredentialsSubmitted_;
};
