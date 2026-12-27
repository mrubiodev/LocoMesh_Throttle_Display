#pragma once

#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include "../../core/IWebPanel.h"
#include "../../core/IWifiManager.h"
#include "../../core/ICommandStationClient.h"
#include "../../core/ISettingsStore.h"
#include "../../core/ISnifferLog.h"
#include "../../domain/Locomotive.h"
#include "../../domain/Turnout.h"
#include "../../shared/z21_lan_protocol.h"
#include "portal_html.h"

// ============================================================================
// EspWebPanel
//
// Unica implementacion de IWebPanel: sirve tanto el portal cautivo de
// configuracion WiFi (heredado de la version anterior, EspCaptivePortal)
// como el panel de control por web (control de locomotoras/desvios,
// sniffer de trafico Z21, IP de la central) que pidio Mario para no
// depender solo de la pantalla tactil.
//
// TENSION DE DISENO reconocida a proposito: esta clase depende de 6
// interfaces/tipos distintos (IWifiManager, ICommandStationClient,
// ISettingsStore, ISnifferLog, Locomotive&, Turnout*). Es mucho para una
// sola clase (roza SRP). Se acepta conscientemente porque es, en esencia,
// la MISMA informacion que ya exponen ThrottleScreen + TurnoutScreen +
// SettingsScreen + Z21HostScreen juntas, solo que renderizada como HTML en
// vez de en el TFT -- partirla en varias clases (una por pagina) anadiria
// una capa de indireccion sin beneficio real en un proyecto de este
// tamano, y complicaria compartir la cabecera/pie HTML comunes. Si este
// panel sigue creciendo (mas paginas, mas dependencias), reconsiderar.
//
// NO BLOQUEA: handleClient() solo atiende lo que ya esta pendiente (DNS y
// HTTP no bloqueantes), pensado para llamarse en CADA iteracion de
// loop(), este o no activo el modo AP (a diferencia de la version
// anterior, ver IWebPanel.h).
// ============================================================================
class EspWebPanel : public IWebPanel {
public:
    // Las credenciales de autenticacion YA NO se pasan por constructor
    // (nada hardcodeado en NetworkConfig.h ni en main.cpp): begin() las
    // carga desde settings_ (ISettingsStore::loadWebAuth, /webauth.cfg
    // en LittleFS), configuradas por el propio usuario desde /auth. Sin
    // nada guardado (primer arranque), el panel arranca ABIERTO.
    //
    // onLocoChanged: se invoca al confirmar un cambio de locomotora
    // desde "/loco/save" (reciente o direccion nueva). NO se resuelve
    // aqui dentro (no se toca loco_.setAddress() ni se llama a
    // ISettingsStore::saveRecentLocos() directamente desde esta clase):
    // main.cpp ya tiene esa logica en selectLoco() (compartida con
    // LocoSelectScreen via el mismo camino), asi que este panel delega
    // en vez de duplicarla -- mismo patron que setOnCredentialsSubmitted
    // en IWebPanel para el WiFi.
    using ChangeLocoCallback = std::function<void(uint16_t address)>;

    // Cambiar las credenciales del AP de configuracion vive en
    // WifiConnectionManager (app/), NO en EspWebPanel (infrastructure/):
    // por regla DIP de este proyecto (ver AGENT.md seccion 2),
    // infrastructure/ nunca conoce clases concretas de app/. Dos
    // callbacks en vez de una referencia directa, mismo motivo que
    // ChangeLocoCallback arriba -- ademas evitan una dependencia
    // circular real: WifiConnectionManager ya depende de IWebPanel (que
    // EspWebPanel implementa), asi que EspWebPanel dependiendo a su vez
    // de WifiConnectionManager crearia un ciclo entre ambos concretos.
    using ChangeApCredentialsCallback = std::function<void(const String& ssid, const String& password)>;
    using GetApSsidCallback = std::function<String()>;

    EspWebPanel(IWifiManager& wifi, ICommandStationClient& station,
                ISettingsStore& settings, ISnifferLog& snifferLog,
                Locomotive& loco, Turnout* turnouts, uint8_t turnoutCount,
                ChangeLocoCallback onLocoChanged,
                ISettingsStore::Signal* signals, uint8_t& signalCount,
                ChangeApCredentialsCallback onApCredentialsChanged,
                GetApSsidCallback getApSsid)
        : wifi_(wifi), station_(station), settings_(settings),
          snifferLog_(snifferLog), loco_(loco), turnouts_(turnouts),
          turnoutCount_(turnoutCount), onLocoChanged_(onLocoChanged),
          signals_(signals), signalCount_(signalCount),
          onApCredentialsChanged_(onApCredentialsChanged), getApSsid_(getApSsid),
          server_(80) {}

    void begin() override {
        // settings_.begin() ya se ha llamado desde main.cpp::setup() antes
        // de esto (mismo requisito que loadTouchCalibration/loadWifiNetworks).
        // Sin credenciales guardadas, loadWebAuth() devuelve false y
        // authPassword_ se queda vacio -> requireAuth() deja pasar a todos
        // (ver su comentario).
        settings_.loadWebAuth(authUser_, authPassword_);

        server_.on("/", HTTP_GET, [this]() { if (requireWifiAuth()) handleRoot(); });

        // Only requests addressed to the captive AP bypass configured auth.
        // STA clients must not be able to replace stored WiFi credentials.
        server_.on("/wifi", HTTP_GET, [this]() { if (requireWifiAuth()) handleWifiForm(); });
        server_.on("/wifi/scan", HTTP_GET, [this]() { if (requireWifiAuth()) handleWifiScan(); });
        server_.on("/wifi/save", HTTP_POST, [this]() { if (requireWifiAuth()) handleWifiSave(); });

        server_.on("/control", HTTP_GET, [this]() { if (requireAuth()) handleControlPage(); });
        server_.on("/control/drive", HTTP_POST,
                   [this]() { if (requireAuth()) handleControlDrive(); });
        server_.on("/control/function", HTTP_POST,
                   [this]() { if (requireAuth()) handleControlFunction(); });
        server_.on("/control/estop", HTTP_POST,
                   [this]() { if (requireAuth()) handleControlEstop(); });

        server_.on("/loco", HTTP_GET, [this]() { if (requireAuth()) handleLocoPage(); });
        server_.on("/loco/save", HTTP_POST, [this]() { if (requireAuth()) handleLocoSave(); });

        server_.on("/favorites", HTTP_GET, [this]() { if (requireAuth()) handleFavoritesPage(); });
        server_.on("/favorites/save", HTTP_POST,
                   [this]() { if (requireAuth()) handleFavoritesSave(); });
        server_.on("/favorites/delete", HTTP_POST,
                   [this]() { if (requireAuth()) handleFavoritesDelete(); });

        server_.on("/signals", HTTP_GET, [this]() { if (requireAuth()) handleSignalsPage(); });
        server_.on("/signals/save", HTTP_POST,
                   [this]() { if (requireAuth()) handleSignalsSave(); });
        server_.on("/signals/delete", HTTP_POST,
                   [this]() { if (requireAuth()) handleSignalsDelete(); });
        server_.on("/signals/control", HTTP_POST,
                   [this]() { if (requireAuth()) handleSignalsControl(); });
        server_.on("/signals/aspects", HTTP_GET,
                   [this]() { if (requireAuth()) handleSignalAspectsPage(); });
        server_.on("/signals/aspects/save", HTTP_POST,
                   [this]() { if (requireAuth()) handleSignalAspectsSave(); });
        server_.on("/signals/aspects/delete", HTTP_POST,
                   [this]() { if (requireAuth()) handleSignalAspectsDelete(); });

        server_.on("/turnouts", HTTP_GET, [this]() { if (requireAuth()) handleTurnoutsPage(); });
        server_.on("/turnouts/toggle", HTTP_POST,
                   [this]() { if (requireAuth()) handleTurnoutsToggle(); });

        server_.on("/sniffer", HTTP_GET, [this]() { if (requireAuth()) handleSnifferPage(); });
        server_.on("/sniffer/toggle", HTTP_POST,
                   [this]() { if (requireAuth()) handleSnifferToggle(); });

        server_.on("/z21host", HTTP_GET, [this]() { if (requireAuth()) handleZ21HostPage(); });
        server_.on("/z21host/save", HTTP_POST,
                   [this]() { if (requireAuth()) handleZ21HostSave(); });

        server_.on("/network", HTTP_GET, [this]() { if (requireAuth()) handleNetworkPage(); });
        server_.on("/network/save", HTTP_POST,
                   [this]() { if (requireAuth()) handleNetworkSave(); });

        server_.on("/calibration/reset", HTTP_POST,
                   [this]() { if (requireAuth()) handleCalibrationReset(); });

        server_.on("/auth", HTTP_GET, [this]() { if (requireAuth()) handleAuthPage(); });
        server_.on("/auth/save", HTTP_POST, [this]() { if (requireAuth()) handleAuthSave(); });

        server_.onNotFound([this]() { handleNotFound(); });
        server_.begin();
    }

    void handleClient() override {
        if (captiveDnsActive_) {
            dnsServer_.processNextRequest();
        }
        server_.handleClient();
    }

    void enableCaptiveDns(const String& apIp) override {
        apIp_ = apIp;
        IPAddress ip;
        ip.fromString(apIp);
        dnsServer_.start(kDnsPort, "*", ip); // "*" = responde cualquier dominio con 'ip'
        captiveDnsActive_ = true;
    }

    void disableCaptiveDns() override {
        dnsServer_.stop();
        captiveDnsActive_ = false;
    }

    void setOnCredentialsSubmitted(
        std::function<void(const String&, const String&)> callback) override {
        onCredentialsSubmitted_ = callback;
    }

private:
    static constexpr uint8_t kDnsPort = 53;
    static constexpr uint8_t kMaxScanResults = 10;

    // ------------------------------------------------------------------
    // "/" -- durante el portal cautivo (AP activo), redirige a /wifi
    // (mismo criterio que el portal anterior: lo primero que se ve al
    // conectarse al AP es "configura tu red"). Fuera de eso, dashboard
    // con estado + enlaces al resto de paginas.
    // ------------------------------------------------------------------
    void handleRoot() {
        if (captiveDnsActive_) {
            server_.sendHeader("Location", "/wifi", true);
            server_.send(302, "text/plain", "");
            return;
        }

        beginPage("Z21 Throttle");
        server_.sendContent("<h1>Z21 Throttle</h1>");

        sendConnectionStatus();

        server_.sendContent(
            "<nav class=\"menu\">"
            "<a href=\"/control\">Control de locomotora</a>"
            "<a href=\"/loco\">Cambiar locomotora</a>"
            "<a href=\"/favorites\">Favoritos</a>"
            "<a href=\"/turnouts\">Desvios</a>"
            "<a href=\"/signals\">Senales</a>"
            "<a href=\"/sniffer\">Sniffer Z21</a>"
            "<a href=\"/z21host\">Central Z21</a>"
            "<a href=\"/wifi\">WiFi</a>"
            "<a href=\"/network\">Red avanzado</a>"
            "<a href=\"/auth\">Autenticacion del panel</a>"
            "</nav>");

        // "Zona de emergencia" a proposito en el dashboard (no escondida
        // en un submenu): si la pantalla tactil no responde bien, este es
        // precisamente el sitio donde alguien va a mirar primero. Sin
        // dialogo de confirmacion JS, mismo criterio que el resto de
        // botones "danger" de este panel (favoritos/senales al borrar) --
        // el propio clic ya es la confirmacion, no hace falta duplicarla.
        server_.sendContent(
            "<div class=\"card\">"
            "<p><b>Pantalla tactil no responde bien</b></p>"
            "<p class=\"hint\">Borra la calibracion guardada y reinicia el "
            "dispositivo: al arrancar ira DIRECTO al asistente de "
            "calibracion (4 esquinas), sin pasar por ninguna pantalla que "
            "dependa de un touch ya calibrado.</p>"
            "<form method=\"POST\" action=\"/calibration/reset\">"
            "<button type=\"submit\" class=\"danger\">Forzar recalibracion "
            "y reiniciar</button>"
            "</form></div>");
        endPage();
    }

    void handleCalibrationReset() {
        settings_.clearTouchCalibration();
        beginPage("Recalibrando");
        server_.sendContent(
            "<h1>Recalibrando</h1>"
            "<p>Calibracion borrada. El dispositivo se esta reiniciando "
            "ahora mismo -- en unos segundos, la pantalla fisica mostrara "
            "el asistente de calibracion (toca las 4 esquinas que te "
            "pida). Este panel web volvera a responder en cuanto termine "
            "de arrancar y reconecte al WiFi.</p>");
        endPage();
        server_.client().flush(); // asegura que la respuesta sale ANTES del reinicio
        delay(500); // margen para que el navegador reciba la respuesta completa
        ESP.restart();
    }

    // Reutilizado en "/", "/z21host" y "/network": el mismo resumen de
    // "como estamos" (a que red WiFi estamos conectados y si la central
    // Z21 responde) es precisamente lo mas util de ver justo mientras se
    // esta cambiando algo relacionado -- confirma en el momento si el
    // cambio funciono, sin tener que volver al dashboard.
    void sendConnectionStatus() {
        server_.sendContent("<p class=\"status\">WiFi: ");
        server_.sendContent(wifi_.isConnected()
                                 ? ("conectado (" + wifi_.currentSsid() + ", " +
                                    wifi_.localIp() + ")")
                                 : String("desconectado"));
        server_.sendContent("<br>Central Z21: ");
        server_.sendContent(station_.isConnected() ? "conectada (" : "sin confirmar (");
        server_.sendContent(station_.hostIp() + ":" + String(station_.hostPort()) + ")</p>");
    }

    // ------------------------------------------------------------------
    // WiFi: formulario estatico (gzip, portal_html.h) + JSON de escaneo +
    // guardado. Practicamente igual que el EspCaptivePortal original,
    // solo que ahora vive bajo /wifi en vez de en "/".
    // ------------------------------------------------------------------
    void handleWifiForm() {
        server_.sendHeader("Content-Encoding", "gzip");
        server_.send_P(200, "text/html", reinterpret_cast<PGM_P>(PORTAL_HTML_GZ),
                       PORTAL_HTML_GZ_LEN);
    }

    void handleWifiScan() {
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

    void handleWifiSave() {
        String ssid = server_.arg("ssid");
        String password = server_.arg("password");
        if (ssid.length() == 0 || ssid.length() > 32 || password.length() > 64 ||
            (password.length() > 0 && password.length() < 8)) {
            server_.send(400, "text/plain", "SSID o contrasena no validos");
            return;
        }

        server_.send(200, "text/html",
                     "<!DOCTYPE html><html lang=\"es\"><body "
                     "style=\"font-family:sans-serif;background:#111;color:#eee;"
                     "padding:20px\"><h3>Guardado</h3><p>Intentando conectar a \"" +
                         htmlEscape(ssid) +
                         "\" en segundo plano. Puedes cerrar esta pagina; si falla, "
                         "el dispositivo seguira mostrando el portal para "
                         "reintentar.</p></body></html>");

        // El callback solo persiste/inicia la conexion (no bloquea, ver
        // contrato de IWebPanel::setOnCredentialsSubmitted).
        if (onCredentialsSubmitted_) {
            onCredentialsSubmitted_(ssid, password);
        }
    }

    // ------------------------------------------------------------------
    // "/control" -- estado actual de Locomotive& loco_ (la MISMA
    // instancia que mantiene main.cpp via onLocoInfoReceived, ver
    // comentario de cabecera): no hay una query sincrona "pideselo a la
    // via y espera": este panel muestra lo ultimo que se sabe, igual que
    // ThrottleScreen. Al enviar un comando, actualiza loco_ de forma
    // OPTIMISTA (igual que ThrottleScreen::onTouch) y lo manda a la via;
    // la version definitiva llega despues por el broadcast de siempre.
    // ------------------------------------------------------------------
    void handleControlPage() {
        beginPage("Control de locomotora");
        server_.sendContent("<h1>Control de locomotora</h1>");
        server_.sendContent("<p><a href=\"/\">&larr; Volver</a></p>");

        server_.sendContent("<p class=\"status\">Direccion DCC: " +
                             String(loco_.address()) + " &nbsp; "
                             "<a href=\"/loco\">Cambiar</a></p>");

        server_.sendContent(
            "<form method=\"POST\" action=\"/control/drive\">"
            "<label>Velocidad (0-126)</label>"
            "<input type=\"number\" name=\"speed\" min=\"0\" max=\"126\" value=\"" +
            String(loco_.speedStep()) + "\">"
            "<label><input type=\"radio\" name=\"direction\" value=\"forward\"");
        server_.sendContent(loco_.direction() == Direction::Forward ? " checked" : "");
        server_.sendContent(
            "> Adelante</label> "
            "<label><input type=\"radio\" name=\"direction\" value=\"reverse\"");
        server_.sendContent(loco_.direction() == Direction::Reverse ? " checked" : "");
        server_.sendContent(
            "> Atras</label>"
            "<button type=\"submit\">Aplicar velocidad</button>"
            "</form>");

        server_.sendContent(
            "<form method=\"POST\" action=\"/control/estop\">"
            "<button type=\"submit\" class=\"danger\">PARADA DE EMERGENCIA</button>"
            "</form>");

        server_.sendContent("<h2>Funciones</h2><form method=\"POST\" "
                             "action=\"/control/function\"><div class=\"fgrid\">");
        for (uint8_t i = 0; i < Locomotive::kFunctionCount; ++i) {
            bool on = loco_.function(i);
            server_.sendContent("<label class=\"fchk" + String(on ? " on" : "") +
                                 "\"><input type=\"checkbox\" name=\"f" + String(i) +
                                 "\"" + String(on ? " checked" : "") + "> F" +
                                 String(i) + "</label>");
        }
        server_.sendContent("</div><button type=\"submit\">Aplicar funciones</button></form>");
        endPage();
    }

    void handleControlDrive() {
        uint16_t speed;
        const String rawDirection = server_.arg("direction");
        if (!parseUnsigned(server_.arg("speed"), Locomotive::kMaxSpeedSteps, speed) ||
            (rawDirection != "reverse" && rawDirection != "forward")) {
            server_.send(400, "text/plain", "Velocidad o direccion no validas");
            return;
        }
        Direction direction = rawDirection == "reverse" ? Direction::Reverse
                                                                     : Direction::Forward;

        loco_.setSpeedStep(static_cast<uint8_t>(speed));
        loco_.setDirection(direction);
        station_.setLocoSpeed(loco_.address(), loco_.speedStep(), loco_.direction());

        redirectTo("/control");
    }

    void handleControlFunction() {
        // Formulario con checkboxes f0..f28: los presentes = ON, los
        // ausentes = OFF (asi funcionan los checkboxes HTML). Solo se
        // manda un LAN_X_SET_LOCO_FUNCTION por indice que REALMENTE
        // cambia, para no saturar la via con 29 paquetes cuando el
        // usuario solo toco una casilla.
        for (uint8_t i = 0; i < Locomotive::kFunctionCount; ++i) {
            bool on = server_.hasArg("f" + String(i));
            if (on != loco_.function(i)) {
                loco_.setFunction(i, on);
                station_.setLocoFunction(loco_.address(), i, on);
            }
        }
        redirectTo("/control");
    }

    void handleControlEstop() {
        loco_.emergencyStop();
        station_.emergencyStopAll();
        redirectTo("/control");
    }

    // ------------------------------------------------------------------
    // "/loco" -- cambiar que locomotora se controla: mismas "recientes"
    // que LocoSelectScreen en la pantalla tactil (ISettingsStore::
    // loadRecentLocos, misma fuente de datos, un solo sitio donde se
    // guardan) mas un campo para escribir una direccion nueva a mano.
    // Deliberadamente sin nombres personalizados, mismo motivo que en
    // LocoSelectScreen.h (YAGNI: haria falta un input de texto asociado
    // a cada direccion y logica de edicion, no solo de lectura).
    // ------------------------------------------------------------------
    void handleLocoPage() {
        uint16_t recents[ISettingsStore::kMaxRecentLocos];
        uint8_t recentCount = settings_.loadRecentLocos(recents);
        ISettingsStore::FavoriteLoco favorites[ISettingsStore::kMaxFavoriteLocos];
        uint8_t favoriteCount = settings_.loadFavoriteLocos(favorites);

        beginPage("Cambiar locomotora");
        server_.sendContent("<h1>Cambiar locomotora</h1>");
        server_.sendContent("<p><a href=\"/control\">&larr; Volver</a></p>");
        server_.sendContent("<p class=\"status\">Locomotora activa: " +
                             String(loco_.address()) + "</p>");

        if (favoriteCount > 0) {
            server_.sendContent(
                "<h2>Favoritos</h2><p><a href=\"/favorites\">Gestionar favoritos</a></p>");
            for (uint8_t i = 0; i < favoriteCount; ++i) {
                server_.sendContent(
                    "<form method=\"POST\" action=\"/loco/save\" style=\"display:inline\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" +
                    String(favorites[i].address) + "\">"
                    "<button type=\"submit\"" +
                    String(favorites[i].address == loco_.address() ? " disabled" : "") + ">" +
                    htmlEscape(favorites[i].name) + " (#" + String(favorites[i].address) +
                    ")</button>"
                    "</form> ");
            }
        } else {
            server_.sendContent(
                "<h2>Favoritos</h2><p class=\"hint\">Sin favoritos todavia. "
                "<a href=\"/favorites\">Anadir uno</a></p>");
        }

        if (recentCount > 0) {
            server_.sendContent("<h2>Recientes</h2>");
            for (uint8_t i = 0; i < recentCount; ++i) {
                server_.sendContent(
                    "<form method=\"POST\" action=\"/loco/save\" style=\"display:inline\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" +
                    String(recents[i]) + "\">"
                    "<button type=\"submit\"" +
                    String(recents[i] == loco_.address() ? " disabled" : "") + ">Loco #" +
                    String(recents[i]) + "</button>"
                    "</form> ");
            }
        }

        server_.sendContent(
            "<h2>Nueva direccion</h2>"
            "<form method=\"POST\" action=\"/loco/save\">"
            "<input type=\"number\" name=\"address\" min=\"1\" max=\"9999\" "
            "placeholder=\"1-9999\">"
            "<button type=\"submit\">Cambiar</button>"
            "</form>");
        endPage();
    }

    void handleLocoSave() {
        long address = server_.arg("address").toInt();
        if (address >= 1 && address <= 9999 && onLocoChanged_) {
            onLocoChanged_(static_cast<uint16_t>(address));
        }
        redirectTo("/control");
    }

    // ------------------------------------------------------------------
    // "/favorites" -- alta/baja/renombrado de favoritos (ver
    // ISettingsStore::FavoriteLoco). A diferencia de "recientes"
    // (automatico, ver /loco), esto es 100% manual: nada se anade ni se
    // borra solo. La direccion es la clave: no puede haber dos favoritos
    // con la misma (handleFavoritesSave hace upsert por direccion, ver
    // ahi el motivo de no exigir un id separado).
    // ------------------------------------------------------------------
    void handleFavoritesPage() {
        ISettingsStore::FavoriteLoco favorites[ISettingsStore::kMaxFavoriteLocos];
        uint8_t count = settings_.loadFavoriteLocos(favorites);

        beginPage("Favoritos");
        server_.sendContent("<h1>Favoritos</h1>");
        server_.sendContent("<p><a href=\"/loco\">&larr; Volver</a></p>");

        if (count == 0) {
            server_.sendContent("<p class=\"hint\">Sin favoritos todavia.</p>");
        } else {
            server_.sendContent(
                "<table class=\"tbl\"><tr><th>Direccion</th><th>Nombre</th>"
                "<th></th><th></th></tr>");
            for (uint8_t i = 0; i < count; ++i) {
                server_.sendContent(
                    "<tr><td>#" + String(favorites[i].address) + "</td>"
                    "<td><form method=\"POST\" action=\"/favorites/save\" style=\"display:flex;gap:6px\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" +
                    String(favorites[i].address) + "\">"
                    "<input type=\"text\" name=\"name\" maxlength=\"" +
                    String(ISettingsStore::kMaxFavoriteNameLength) + "\" value=\"" +
                    htmlEscape(favorites[i].name) + "\">"
                    "<button type=\"submit\">Renombrar</button>"
                    "</form></td>"
                    "<td><form method=\"POST\" action=\"/loco/save\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" +
                    String(favorites[i].address) + "\">"
                    "<button type=\"submit\">Usar</button>"
                    "</form></td>"
                    "<td><form method=\"POST\" action=\"/favorites/delete\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" +
                    String(favorites[i].address) + "\">"
                    "<button type=\"submit\" class=\"danger\">Borrar</button>"
                    "</form></td></tr>");
            }
            server_.sendContent("</table>");
        }

        if (count >= ISettingsStore::kMaxFavoriteLocos) {
            server_.sendContent(
                "<p class=\"hint\">Limite de " +
                String(static_cast<int>(ISettingsStore::kMaxFavoriteLocos)) +
                " favoritos alcanzado: borra alguno para anadir otro.</p>");
        } else {
            server_.sendContent(
                "<h2>Anadir favorito</h2>"
                "<form method=\"POST\" action=\"/favorites/save\">"
                "<label>Direccion</label>"
                "<input type=\"number\" name=\"address\" min=\"1\" max=\"9999\" placeholder=\"1-9999\">"
                "<label>Nombre</label>"
                "<input type=\"text\" name=\"name\" maxlength=\"" +
                String(ISettingsStore::kMaxFavoriteNameLength) +
                "\" placeholder=\"p.ej. Locomotora vapor\">"
                "<button type=\"submit\">Guardar</button>"
                "</form>");
        }
        endPage();
    }

    void handleFavoritesSave() {
        long addressArg = server_.arg("address").toInt();
        String name = server_.arg("name");
        if (addressArg < 1 || addressArg > 9999 || name.length() == 0) {
            redirectTo("/favorites"); // formulario invalido, no se toca nada guardado
            return;
        }
        uint16_t address = static_cast<uint16_t>(addressArg);
        if (name.length() > ISettingsStore::kMaxFavoriteNameLength) {
            name = name.substring(0, ISettingsStore::kMaxFavoriteNameLength);
        }

        ISettingsStore::FavoriteLoco favorites[ISettingsStore::kMaxFavoriteLocos];
        uint8_t count = settings_.loadFavoriteLocos(favorites);

        // Upsert por direccion: si ya existe, se renombra in-place; si no,
        // se anade al final (si hay hueco). Sin id separado a proposito:
        // la propia direccion DCC ya identifica de forma unica a la
        // locomotora, anadir un id interno solo duplicaria esa funcion.
        bool found = false;
        for (uint8_t i = 0; i < count; ++i) {
            if (favorites[i].address == address) {
                favorites[i].name = name;
                found = true;
                break;
            }
        }
        if (!found) {
            if (count >= ISettingsStore::kMaxFavoriteLocos) {
                redirectTo("/favorites"); // sin hueco, no se anade (ver aviso en la pagina)
                return;
            }
            favorites[count].address = address;
            favorites[count].name = name;
            ++count;
        }
        settings_.saveFavoriteLocos(favorites, count);
        redirectTo("/favorites");
    }

    void handleFavoritesDelete() {
        long addressArg = server_.arg("address").toInt();
        uint16_t address = static_cast<uint16_t>(addressArg);

        ISettingsStore::FavoriteLoco favorites[ISettingsStore::kMaxFavoriteLocos];
        uint8_t count = settings_.loadFavoriteLocos(favorites);

        uint8_t writeIndex = 0;
        for (uint8_t i = 0; i < count; ++i) {
            if (favorites[i].address != address) {
                if (writeIndex != i) favorites[writeIndex] = favorites[i];
                ++writeIndex;
            }
        }
        settings_.saveFavoriteLocos(favorites, writeIndex);
        redirectTo("/favorites");
    }

    // ------------------------------------------------------------------
    // "/turnouts" -- mismo patron que /control: lee/escribe sobre el
    // array Turnout* turnouts_ que main.cpp ya mantiene sincronizado via
    // onTurnoutInfoReceived (ver TurnoutScreen::refreshFromStation, el
    // equivalente en pantalla).
    // ------------------------------------------------------------------
    void handleTurnoutsPage() {
        beginPage("Desvios");
        server_.sendContent("<h1>Desvios</h1><p><a href=\"/\">&larr; Volver</a></p>");
        server_.sendContent("<table class=\"tbl\"><tr><th>Desvio</th><th>Estado</th><th></th></tr>");
        for (uint8_t i = 0; i < turnoutCount_; ++i) {
            const Turnout& t = turnouts_[i];
            bool diverging = t.state() == TurnoutState::Diverging;
            server_.sendContent(
                "<tr><td>" + t.label() + " (" + String(t.address()) + ")</td><td>" +
                (diverging ? "Desviado" : "Recto") + "</td><td>"
                "<form method=\"POST\" action=\"/turnouts/toggle\">"
                "<input type=\"hidden\" name=\"address\" value=\"" + String(t.address()) +
                "\"><input type=\"hidden\" name=\"diverging\" value=\"" +
                (diverging ? "0" : "1") + "\">"
                "<button type=\"submit\">Cambiar a " +
                (diverging ? "recto" : "desviado") + "</button>"
                "</form></td></tr>");
        }
        server_.sendContent("</table>");
        endPage();
    }

    void handleTurnoutsToggle() {
        uint16_t address;
        const String state = server_.arg("diverging");
        if (!parseUnsigned(server_.arg("address"), 65535, address) || (state != "0" && state != "1")) {
            server_.send(400, "text/plain", "Desvio no valido"); return;
        }
        bool diverging = state == "1";

        for (uint8_t i = 0; i < turnoutCount_; ++i) {
            if (turnouts_[i].address() == address) {
                turnouts_[i].setState(diverging ? TurnoutState::Diverging
                                                 : TurnoutState::Straight);
                station_.setTurnout(address, diverging);
                redirectTo("/turnouts");
                return;
            }
        }
        server_.send(404, "text/plain", "Desvio no configurado");
    }

    // ------------------------------------------------------------------
    // "/signals" -- gestion + control de senales (ISettingsStore::Signal).
    // Dos "kind":
    //   - Simple: 2 aspectos FIJOS (rojo/verde), MISMO comando que un
    //     desvio (station_.setTurnout()) -- para senales de 2 luces
    //     cableadas igual que un desvio.
    //   - Extended: aspectos LIBRES definidos por el usuario (gestionados
    //     en "/signals/aspects"), LAN_X_SET_EXT_ACCESSORY
    //     (station_.setExtAccessory()).
    //
    // signals_/signalCount_ son el array COMPARTIDO de main.cpp (mismo
    // patron que turnouts_): el estado EN VIVO (currentAspectValue/
    // currentAspectKnown) lo actualiza main.cpp desde fuera de esta clase
    // (onTurnoutInfoReceived para Simple, onExtAccessoryInfoReceived para
    // Extended) -- esta clase solo lo LEE para pintar, y escribe
    // address/label/kind/aspects (config), persistiendo via
    // settings_.saveSignals() en cada cambio (persistSignals()).
    // ------------------------------------------------------------------
    void handleSignalsPage() {
        beginPage("Senales");
        server_.sendContent("<h1>Senales</h1><p><a href=\"/\">&larr; Volver</a></p>");

        if (signalCount_ == 0) {
            server_.sendContent("<p class=\"hint\">Sin senales configuradas todavia.</p>");
        }
        for (uint8_t i = 0; i < signalCount_; ++i) {
            const ISettingsStore::Signal& signal = signals_[i];
            bool extended = signal.kind == ISettingsStore::Signal::Kind::Extended;

            server_.sendContent(
                "<div class=\"card\"><p><b>" + htmlEscape(signal.label) + "</b> (#" +
                String(signal.address) + ", " + String(extended ? "multiaspecto" : "2 aspectos") +
                ")</p>");

            if (signal.currentAspectKnown) {
                server_.sendContent("<p class=\"status\">Estado: " +
                                     describeSignalAspect(signal, signal.currentAspectValue) +
                                     "</p>");
            } else {
                server_.sendContent("<p class=\"hint\">Estado desconocido todavia.</p>");
            }

            if (!extended) {
                server_.sendContent(controlButton(signal.address, 0, "Rojo") +
                                     " " + controlButton(signal.address, 1, "Verde"));
            } else if (signal.aspectCount == 0) {
                server_.sendContent("<p class=\"hint\">Sin aspectos definidos.</p>");
            } else {
                for (uint8_t a = 0; a < signal.aspectCount; ++a) {
                    server_.sendContent(controlButton(signal.address, signal.aspects[a].value,
                                                       signal.aspects[a].name) + " ");
                }
            }
            if (extended) {
                server_.sendContent("<p><a href=\"/signals/aspects?address=" +
                                     String(signal.address) + "\">Editar aspectos</a></p>");
            }
            server_.sendContent(
                "<form method=\"POST\" action=\"/signals/delete\">"
                "<input type=\"hidden\" name=\"address\" value=\"" + String(signal.address) +
                "\"><button type=\"submit\" class=\"danger\">Borrar senal</button></form></div>");
        }

        if (signalCount_ >= ISettingsStore::kMaxSignals) {
            server_.sendContent(
                "<p class=\"hint\">Limite de " + String(static_cast<int>(ISettingsStore::kMaxSignals)) +
                " senales alcanzado: borra alguna para anadir otra.</p>");
        } else {
            server_.sendContent(
                "<h2>Anadir senal</h2>"
                "<form method=\"POST\" action=\"/signals/save\">"
                "<label>Direccion (RawAddress, sin offset)</label>"
                "<input type=\"number\" name=\"address\" min=\"0\" max=\"65535\">"
                "<label>Nombre</label>"
                "<input type=\"text\" name=\"label\" maxlength=\"" +
                String(ISettingsStore::kMaxFavoriteNameLength) +
                "\" placeholder=\"p.ej. Entrada via 2\">"
                "<label>Tipo</label>"
                "<select name=\"kind\">"
                "<option value=\"0\">Simple (2 aspectos, igual que un desvio)</option>"
                "<option value=\"1\">Multiaspecto</option>"
                "</select>"
                "<button type=\"submit\">Guardar</button>"
                "</form>");
        }
        endPage();
    }

    // Boton pequeno reutilizado para cada aspecto (Simple o Extended):
    // un form con address+aspect ocultos hacia /signals/control.
    String controlButton(uint16_t address, uint8_t aspectValue, const String& label) {
        return "<form method=\"POST\" action=\"/signals/control\" style=\"display:inline\">"
               "<input type=\"hidden\" name=\"address\" value=\"" + String(address) + "\">"
               "<input type=\"hidden\" name=\"aspect\" value=\"" + String(aspectValue) + "\">"
               "<button type=\"submit\">" + htmlEscape(label) + "</button></form>";
    }

    // "Rojo"/"Verde" para Simple (nombres fijos, no hay lista de aspectos
    // que consultar); para Extended busca el nombre configurado que
    // coincide con el valor, o "valor N" si no hay ninguno (p.ej. lo puso
    // otro cliente/la MultiMaus con un valor que no esta en la lista).
    String describeSignalAspect(const ISettingsStore::Signal& signal, uint8_t value) {
        if (signal.kind == ISettingsStore::Signal::Kind::Simple) {
            return value != 0 ? "Verde" : "Rojo";
        }
        for (uint8_t a = 0; a < signal.aspectCount; ++a) {
            if (signal.aspects[a].value == value) return htmlEscape(signal.aspects[a].name);
        }
        return "valor " + String(value);
    }

    ISettingsStore::Signal* findSignal(uint16_t address) {
        for (uint8_t i = 0; i < signalCount_; ++i) {
            if (signals_[i].address == address) return &signals_[i];
        }
        return nullptr;
    }

    void persistSignals() { settings_.saveSignals(signals_, signalCount_); }

    void handleSignalsSave() {
        long addressArg = server_.arg("address").toInt();
        String label = server_.arg("label");
        bool extended = server_.arg("kind").toInt() == 1;

        if (addressArg < 0 || addressArg > 65535 || label.length() == 0) {
            redirectTo("/signals"); // formulario invalido, no se toca nada guardado
            return;
        }
        uint16_t address = static_cast<uint16_t>(addressArg);
        if (label.length() > ISettingsStore::kMaxFavoriteNameLength) {
            label = label.substring(0, ISettingsStore::kMaxFavoriteNameLength);
        }
        ISettingsStore::Signal::Kind kind = extended ? ISettingsStore::Signal::Kind::Extended
                                                      : ISettingsStore::Signal::Kind::Simple;

        // Upsert por direccion, mismo criterio que favoritos: cambia
        // nombre/tipo in-place si ya existia, anade si no. Cambiar el
        // "kind" de una senal existente NO borra sus aspectos ya
        // guardados (por si el usuario cambia de opinion y vuelve a
        // Extended), simplemente dejan de mostrarse mientras este en Simple.
        ISettingsStore::Signal* existing = findSignal(address);
        if (existing) {
            existing->label = label;
            existing->kind = kind;
        } else {
            if (signalCount_ >= ISettingsStore::kMaxSignals) {
                redirectTo("/signals"); // sin hueco, no se anade
                return;
            }
            signals_[signalCount_] = ISettingsStore::Signal();
            signals_[signalCount_].address = address;
            signals_[signalCount_].label = label;
            signals_[signalCount_].kind = kind;
            ++signalCount_;
        }
        persistSignals();
        redirectTo("/signals");
    }

    void handleSignalsDelete() {
        uint16_t address = static_cast<uint16_t>(server_.arg("address").toInt());
        uint8_t writeIndex = 0;
        for (uint8_t i = 0; i < signalCount_; ++i) {
            if (signals_[i].address != address) {
                if (writeIndex != i) signals_[writeIndex] = signals_[i];
                ++writeIndex;
            }
        }
        signalCount_ = writeIndex;
        persistSignals();
        redirectTo("/signals");
    }

    void handleSignalsControl() {
        uint16_t address, aspect;
        if (!parseUnsigned(server_.arg("address"), 65535, address) || !parseUnsigned(server_.arg("aspect"), 255, aspect)) {
            server_.send(400, "text/plain", "Senal o aspecto no validos"); return;
        }
        uint8_t aspectValue = static_cast<uint8_t>(aspect);
        ISettingsStore::Signal* signal = findSignal(address);
        if (signal) {
            if (signal->kind == ISettingsStore::Signal::Kind::Simple) {
                // aspecto 0=Rojo(recto), 1=Verde(desviada) -- reutiliza
                // EXACTAMENTE el mismo comando que un desvio, ver
                // comentario de cabecera de esta seccion.
                if (aspectValue > 1) { server_.send(400, "text/plain", "Aspecto no valido"); return; }
                station_.setTurnout(address, aspectValue != 0);
            } else {
                station_.setExtAccessory(address, aspectValue);
            }
        }
        redirectTo("/signals");
    }

    // "/signals/aspects" -- gestion de la lista de aspectos de UNA senal
    // Extended (nombre + valor 0-255). No existe para Simple (sus 2
    // aspectos son fijos, ver handleSignalsPage()).
    void handleSignalAspectsPage() {
        uint16_t address = static_cast<uint16_t>(server_.arg("address").toInt());
        ISettingsStore::Signal* signal = findSignal(address);
        if (!signal) {
            redirectTo("/signals");
            return;
        }

        beginPage("Aspectos");
        server_.sendContent("<h1>Aspectos: " + htmlEscape(signal->label) + "</h1>");
        server_.sendContent("<p><a href=\"/signals\">&larr; Volver</a></p>");

        if (signal->aspectCount == 0) {
            server_.sendContent("<p class=\"hint\">Sin aspectos todavia.</p>");
        } else {
            server_.sendContent("<table class=\"tbl\"><tr><th>Nombre</th><th>Valor</th><th></th></tr>");
            for (uint8_t a = 0; a < signal->aspectCount; ++a) {
                server_.sendContent(
                    "<tr><td>" + htmlEscape(signal->aspects[a].name) + "</td><td>" +
                    String(signal->aspects[a].value) +
                    "</td><td><form method=\"POST\" action=\"/signals/aspects/delete\">"
                    "<input type=\"hidden\" name=\"address\" value=\"" + String(address) + "\">"
                    "<input type=\"hidden\" name=\"index\" value=\"" + String(a) + "\">"
                    "<button type=\"submit\" class=\"danger\">Borrar</button></form></td></tr>");
            }
            server_.sendContent("</table>");
        }

        if (signal->aspectCount >= ISettingsStore::Signal::kMaxAspects) {
            server_.sendContent(
                "<p class=\"hint\">Limite de " +
                String(static_cast<int>(ISettingsStore::Signal::kMaxAspects)) +
                " aspectos alcanzado.</p>");
        } else {
            server_.sendContent(
                "<h2>Anadir aspecto</h2>"
                "<form method=\"POST\" action=\"/signals/aspects/save\">"
                "<input type=\"hidden\" name=\"address\" value=\"" + String(address) + "\">"
                "<label>Nombre</label>"
                "<input type=\"text\" name=\"name\" maxlength=\"" +
                String(ISettingsStore::kMaxFavoriteNameLength) + "\" placeholder=\"p.ej. Verde\">"
                "<label>Valor (0-255)</label>"
                "<input type=\"number\" name=\"value\" min=\"0\" max=\"255\">"
                "<button type=\"submit\">Anadir</button>"
                "</form>");
        }
        endPage();
    }

    void handleSignalAspectsSave() {
        uint16_t address = static_cast<uint16_t>(server_.arg("address").toInt());
        String name = server_.arg("name");
        long valueArg = server_.arg("value").toInt();

        ISettingsStore::Signal* signal = findSignal(address);
        if (signal && name.length() > 0 && valueArg >= 0 && valueArg <= 255 &&
            signal->aspectCount < ISettingsStore::Signal::kMaxAspects) {
            if (name.length() > ISettingsStore::kMaxFavoriteNameLength) {
                name = name.substring(0, ISettingsStore::kMaxFavoriteNameLength);
            }
            signal->aspects[signal->aspectCount].name = name;
            signal->aspects[signal->aspectCount].value = static_cast<uint8_t>(valueArg);
            ++signal->aspectCount;
            persistSignals();
        }
        redirectTo(("/signals/aspects?address=" + String(address)).c_str());
    }

    void handleSignalAspectsDelete() {
        uint16_t address = static_cast<uint16_t>(server_.arg("address").toInt());
        long indexArg = server_.arg("index").toInt();

        ISettingsStore::Signal* signal = findSignal(address);
        if (signal && indexArg >= 0 && indexArg < signal->aspectCount) {
            uint8_t index = static_cast<uint8_t>(indexArg);
            for (uint8_t a = index; static_cast<uint8_t>(a + 1) < signal->aspectCount; ++a) {
                signal->aspects[a] = signal->aspects[a + 1];
            }
            --signal->aspectCount;
            persistSignals();
        }
        redirectTo(("/signals/aspects?address=" + String(address)).c_str());
    }

    // ------------------------------------------------------------------
    // "/sniffer" -- ultimos paquetes Z21 crudos (ISnifferLog::at(),
    // 0=mas reciente), con el nombre del comando si se reconoce el
    // Header/XHeader (shared/z21_lan_protocol.h). Sin decodificar mas
    // alla de eso: es para depurar, no un analizador completo del
    // protocolo -- si hace falta mas detalle, los bytes crudos ya estan.
    // ------------------------------------------------------------------
    void handleSnifferPage() {
        bool enabled = snifferLog_.isEnabled();

        beginPage("Sniffer Z21");
        server_.sendContent(
            "<h1>Sniffer Z21</h1><p><a href=\"/\">&larr; Volver</a> "
            "<a href=\"/sniffer\">Actualizar</a></p>");

        // Toggle: desactivado por defecto (ver RingBufferPacketSniffer),
        // hay que encenderlo aqui a proposito cada vez que se quiera
        // depurar trafico.
        server_.sendContent(
            "<p class=\"status\">Captura: " +
            String(enabled ? "ACTIVADA" : "desactivada") + "</p>");
        server_.sendContent(
            "<form method=\"POST\" action=\"/sniffer/toggle\">"
            "<input type=\"hidden\" name=\"enabled\" value=\"" +
            String(enabled ? "0" : "1") + "\">"
            "<button type=\"submit\"" +
            String(enabled ? " class=\"danger\"" : "") + ">" +
            String(enabled ? "Desactivar" : "Activar") + " captura</button>"
            "</form>");

        server_.sendContent(
            "<table class=\"tbl\"><tr><th>ms</th><th>Sentido</th>"
            "<th>Comando</th><th>Bytes</th></tr>");

        uint8_t total = snifferLog_.count();
        for (uint8_t i = 0; i < total; ++i) {
            SniffedPacket packet = snifferLog_.at(i);
            server_.sendContent(
                "<tr><td>" + String(packet.timestampMs) + "</td><td>" +
                (packet.direction == PacketDirection::Sent ? "&rarr; TX" : "&larr; RX") +
                "</td><td>" + describePacket(packet) + "</td><td class=\"hex\">" +
                hexDump(packet) + "</td></tr>");
        }
        server_.sendContent("</table>");
        if (total == 0) {
            server_.sendContent(
                "<p class=\"hint\">" +
                String(enabled ? "Sin trafico capturado todavia."
                                : "Captura desactivada: activala arriba para "
                                  "empezar a ver trafico Z21.") +
                "</p>");
        }
        endPage();
    }

    void handleSnifferToggle() {
        snifferLog_.setEnabled(server_.arg("enabled") == "1");
        redirectTo("/sniffer");
    }

    // ------------------------------------------------------------------
    // "/z21host" -- misma operacion que Z21HostScreen (pantalla tactil),
    // aqui como formulario web: ICommandStationClient::setHost() para
    // aplicar en caliente + ISettingsStore::saveZ21HostIp() para
    // persistir, identico a main.cpp::onZ21HostConfirmed().
    // ------------------------------------------------------------------
    void handleZ21HostPage() {
        beginPage("Central Z21");
        server_.sendContent("<h1>Central Z21</h1><p><a href=\"/\">&larr; Volver</a></p>");
        sendConnectionStatus();
        server_.sendContent(
            "<form method=\"POST\" action=\"/z21host/save\">"
            "<label>IP de la central</label>"
            "<input type=\"text\" name=\"ip\" value=\"" + station_.hostIp() +
            "\" placeholder=\"192.0.2.1\">"
            "<label>Puerto UDP</label>"
            "<input type=\"number\" name=\"port\" min=\"1\" max=\"65535\" value=\"" +
            String(station_.hostPort()) + "\">"
            "<button type=\"submit\">Guardar</button>"
            "</form>"
            "<p class=\"hint\">El puerto estandar del protocolo LAN Z21 es "
            "21105 -- solo cambialo si tu central/simulador (p.ej. DCC-EX) "
            "usa uno distinto.</p>");
        endPage();
    }

    void handleZ21HostSave() {
        String ip = server_.arg("ip");
        long portArg = server_.arg("port").toInt();
        uint16_t port = (portArg >= 1 && portArg <= 65535)
                             ? static_cast<uint16_t>(portArg)
                             : station_.hostPort(); // puerto invalido/vacio: conserva el actual
        if (isValidIPv4(ip)) {
            station_.setHost(ip, port);
            settings_.saveZ21HostIp(ip);
            settings_.saveZ21HostPort(port);
        }
        redirectTo("/z21host");
    }

    // ------------------------------------------------------------------
    // "/network" -- credenciales del Access Point de configuracion propio
    // (ver WifiConnectionManager, ISettingsStore::saveApPortalCredentials).
    // Distinto de "/wifi" a proposito: "/wifi" es el portal cautivo para
    // UNIRSE a una red (sin autenticacion, alcanzable desde el AP mismo);
    // esto es al reves, configurar el PROPIO AP de fallback, y solo tiene
    // sentido hacerlo ya conectado a una red normal (protegido como el
    // resto de "/network*").
    // ------------------------------------------------------------------
    void handleNetworkPage() {
        beginPage("Red avanzado");
        server_.sendContent("<h1>Red avanzado</h1><p><a href=\"/\">&larr; Volver</a></p>");
        sendConnectionStatus();

        String currentSsid = getApSsid_ ? getApSsid_() : String("");
        server_.sendContent(
            "<h2>Access Point de configuracion (respaldo)</h2>"
            "<p class=\"hint\">Se activa solo cuando el dispositivo no logra "
            "conectar a ninguna red WiFi guardada. Cambiar esto NO afecta a "
            "tu red normal.</p>"
            "<form method=\"POST\" action=\"/network/save\">"
            "<label>SSID del AP</label>"
            "<input type=\"text\" name=\"ap_ssid\" value=\"" + htmlEscape(currentSsid) +
            "\" maxlength=\"32\">"
            "<label>Password del AP (minimo 8 caracteres, o vacio para AP abierto)</label>"
            "<input type=\"text\" name=\"ap_password\" maxlength=\"64\" "
            "placeholder=\"dejar en blanco = AP abierto, sin password\">"
            "<button type=\"submit\">Guardar</button>"
            "</form>"
            "<p class=\"hint\">Nota: el campo de password se manda VACIO si no "
            "escribes nada (no recuerda la anterior) -- si el AP ya tenia "
            "password y quieres conservarla, tienes que volver a escribirla.</p>");
        endPage();
    }

    void handleNetworkSave() {
        String ssid = server_.arg("ap_ssid");
        String password = server_.arg("ap_password");
        if (ssid.length() > 0 && (password.length() == 0 || password.length() >= 8) &&
            onApCredentialsChanged_) {
            onApCredentialsChanged_(ssid, password);
        }
        redirectTo("/network");
    }

    // ------------------------------------------------------------------
    // "/auth" -- alta/baja de la autenticacion del panel web. Sin
    // credenciales guardadas (authPassword_ vacio) esta pagina esta
    // TAN abierta como el resto (requireAuth() deja pasar, ver su
    // comentario): asi es como se pone la PRIMERA password, desde el
    // propio panel y no desde un fichero de config. Una vez configurada,
    // esta pagina queda protegida igual que las demas -- para cambiarla
    // o quitarla hace falta la password actual, igual que cualquier
    // "cambiar mi contrasena" normal.
    // ------------------------------------------------------------------
    void handleAuthPage() {
        beginPage("Autenticacion del panel");
        server_.sendContent(
            "<h1>Autenticacion del panel</h1><p><a href=\"/\">&larr; Volver</a></p>");

        if (authPassword_.length() > 0) {
            server_.sendContent(
                "<p class=\"status\">Activada (usuario: " + htmlEscape(authUser_) +
                ")</p>");
        } else {
            server_.sendContent(
                "<p class=\"status\">Desactivada: cualquiera en la red puede "
                "usar el panel sin login.</p>");
        }

        server_.sendContent(
            "<form method=\"POST\" action=\"/auth/save\">"
            "<label>Usuario</label>"
            "<input type=\"text\" name=\"user\" value=\"" + htmlEscape(authUser_) +
            "\" placeholder=\"mario\">"
            "<label>Password nueva</label>"
            "<input type=\"text\" name=\"password\" placeholder=\"dejar en blanco para desactivar\">"
            "<button type=\"submit\">Guardar</button>"
            "</form>"
            "<p class=\"hint\">Guardar con la password en blanco desactiva la "
            "autenticacion (panel abierto).</p>");
        endPage();
    }

    void handleAuthSave() {
        String user = server_.arg("user");
        String password = server_.arg("password");

        // Password en blanco = desactivar (ver ISettingsStore::saveWebAuth);
        // usuario en blanco con password no vacia no tiene sentido, se
        // rechaza sin tocar nada guardado (evita quedarse con un usuario
        // vacio "porque el formulario se envio mal").
        if (password.length() > 0 && user.length() == 0) {
            redirectTo("/auth");
            return;
        }

        if (settings_.saveWebAuth(user, password)) {
            authUser_ = user;
            authPassword_ = password;
        }
        redirectTo("/auth");
    }

    // Cualquier otra ruta: mientras el portal cautivo esta activo,
    // redirige a "/" (que a su vez redirige a /wifi) -- truco estandar
    // para que las paginas de deteccion de cada sistema operativo
    // terminen abriendo el formulario. Fuera de modo AP, 404 normal.
    void handleNotFound() {
        if (captiveDnsActive_) {
            server_.sendHeader("Location", "http://" + apIp_ + "/", true);
            server_.send(302, "text/plain", "");
            return;
        }
        server_.send(404, "text/plain", "No encontrado");
    }

    // ------------------------------------------------------------------
    // Cabecera/pie HTML comunes a todas las paginas dinamicas (todo
    // menos /wifi, que es el unico HTML ESTATICO -> gzip, ver
    // handleWifiForm). Las dinamicas se envian troceadas con
    // sendContent() en vez de construir un String gigante: cada
    // String::operator+= de las paginas de arriba ya reserva/copia sobre
    // la marcha, trocear evita que ademas se acumule TODO el HTML de la
    // pagina entera en RAM antes de mandar el primer byte.
    // ------------------------------------------------------------------
    void beginPage(const char* title) {
        server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
        server_.send(200, "text/html", "");
        server_.sendContent(
            "<!DOCTYPE html><html lang=\"es\"><head><meta charset=\"UTF-8\">"
            "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
            "<title>");
        server_.sendContent(title);
        server_.sendContent("</title><style>");
        server_.sendContent(kPageStyle);
        server_.sendContent("</style></head><body>");
    }

    void endPage() { server_.sendContent("</body></html>"); }

    // ------------------------------------------------------------------
    // Guard de autenticacion para rutas protegidas (todas salvo /wifi*,
    // ver begin()). authPassword_ vacio = autenticacion desactivada:
    // panel abierto, que es el estado de fabrica (nada hardcodeado, ver
    // ISettingsStore::loadWebAuth) hasta que el usuario la configura el
    // mismo desde /auth. Si esta configurada, usa el soporte HTTP Basic
    // Auth ya incluido en ESP8266WebServer: si falla,
    // requestAuthentication() manda el 401 + WWW-Authenticate y el
    // navegador muestra su propio dialogo de login -- no hace falta una
    // pagina HTML propia para esto.
    //
    // Se llama al PRINCIPIO de cada handler protegido (if (requireAuth())
    // ...), no como middleware centralizado: ESP8266WebServer no separa
    // "matching de ruta" de "ejecucion del handler", asi que no hay un
    // punto unico donde interceptar antes del despacho sin envolver cada
    // server_.on() (que es exactamente lo que hace begin() con el
    // if inline -- explicito y sin magia, a cambio de una linea igual en
    // cada ruta protegida).
    // ------------------------------------------------------------------
    static bool parseUnsigned(const String& raw, uint16_t limit, uint16_t& result) {
        if (raw.length() == 0 || raw.length() > 5) return false;
        uint32_t value = 0;
        for (unsigned int i = 0; i < raw.length(); ++i) {
            const char c = raw[i];
            if (c < '0' || c > '9') return false;
            value = value * 10 + (c - '0');
            if (value > limit) return false;
        }
        result = static_cast<uint16_t>(value);
        return true;
    }

    bool requireWifiAuth() {
        IPAddress portalIp;
        if (captiveDnsActive_ && portalIp.fromString(apIp_) && server_.client().localIP() == portalIp) return true;
        return requireAuth();
    }

    bool requireAuth() {
        if (authPassword_.length() == 0) return true;
        if (server_.authenticate(authUser_.c_str(), authPassword_.c_str())) return true;
        server_.requestAuthentication(BASIC_AUTH, "Z21 Throttle");
        return false;
    }

    void redirectTo(const char* path) {
        server_.sendHeader("Location", path, true);
        server_.send(303, "text/plain", "");
    }

    // Nombre del comando si el Header/XHeader se reconoce (constantes de
    // shared/z21_lan_protocol.h), o "?" si no. Solo cubre lo que este
    // cliente ya sabe construir/parsear -- ampliar aqui segun se anadan
    // mas comandos a Z21Protocol.h.
    static String describePacket(const SniffedPacket& packet) {
        if (packet.length < 4) return "?";
        uint16_t header = static_cast<uint16_t>(packet.data[2]) |
                           (static_cast<uint16_t>(packet.data[3]) << 8);
        if (header == LAN_GET_SERIAL_NUMBER) return "GET_SERIAL_NUMBER";
        if (header == LAN_LOGOFF) return "LOGOFF";
        if (header == LAN_SET_BROADCASTFLAGS) return "SET_BROADCASTFLAGS";
        if (header == LAN_SYSTEMSTATE_DATACHANGED) return "SYSTEMSTATE_DATACHANGED";
        if (header != LAN_X) return "Header 0x" + String(header, HEX);

        if (packet.length < 5) return "LAN_X (?)";
        uint8_t xHeader = packet.data[4];
        switch (xHeader) {
            case X_HEADER_SET_STOP: return "X_SET_STOP";
            case X_HEADER_SET_TURNOUT: return "X_SET_TURNOUT";
            case X_HEADER_GET_LOCO_INFO: return "X_GET_LOCO_INFO";
            case X_HEADER_SET_LOCO_DRIVE: return "X_SET_LOCO_DRIVE / X_SET_LOCO_FUNCTION";
            case X_HEADER_LOCO_INFO: return "X_LOCO_INFO";
            case X_HEADER_TURNOUT_INFO: return "X_TURNOUT_INFO";
            case X_HEADER_BC_TRACK_POWER: return "X_BC_TRACK_POWER";
            case X_HEADER_BC_STOPPED: return "X_BC_STOPPED";
            default: break;
        }
        // X_HEADER_GET_VERSION/SET_TRACK_POWER/GET_STATUS comparten 0x21:
        // se distinguen por DB0 (packet.data[5]), no por el XHeader solo.
        if (xHeader == X_HEADER_SET_TRACK_POWER && packet.length >= 6) {
            uint8_t db0 = packet.data[5];
            if (db0 == 0x21) return "X_GET_VERSION";
            if (db0 == 0x24) return "X_GET_STATUS";
            if (db0 == 0x80) return "X_SET_TRACK_POWER_OFF";
            if (db0 == 0x81) return "X_SET_TRACK_POWER_ON";
        }
        return "X-Header 0x" + String(xHeader, HEX);
    }

    static String hexDump(const SniffedPacket& packet) {
        String out;
        uint8_t shown = packet.length < SniffedPacket::kMaxCapturedBytes
                            ? packet.length
                            : SniffedPacket::kMaxCapturedBytes;
        for (uint8_t i = 0; i < shown; ++i) {
            if (i > 0) out += ' ';
            if (packet.data[i] < 0x10) out += '0';
            out += String(packet.data[i], HEX);
        }
        if (packet.length > SniffedPacket::kMaxCapturedBytes) out += " ...";
        return out;
    }

    // Validacion basica "a.b.c.d" (4 octetos 0-255), mismo criterio que
    // Z21HostScreen::isValidIPv4 (pantalla tactil) -- duplicado a
    // proposito: son dos formularios de entrada distintos (touch vs web)
    // sin una dependencia natural entre si, y la validacion es de pocas
    // lineas; extraerla a un helper compartido solo por esto no
    // compensa la indireccion.
    static bool isValidIPv4(const String& value) {
        uint8_t octetCount = 0;
        int start = 0;
        for (int i = 0; i <= static_cast<int>(value.length()); ++i) {
            bool atEnd = i == static_cast<int>(value.length());
            if (atEnd || value[i] == '.') {
                int groupLen = i - start;
                if (groupLen == 0 || groupLen > 3) return false;
                for (int j = start; j < i; ++j) {
                    if (!isDigit(value[j])) return false;
                }
                int octetValue = value.substring(start, i).toInt();
                if (octetValue < 0 || octetValue > 255) return false;
                ++octetCount;
                start = i + 1;
                if (!atEnd && octetCount > 4) return false;
            }
        }
        return octetCount == 4;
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

    // CSS compartido por todas las paginas dinamicas. static constexpr (NO
    // #define: un macro aqui se fugaria fuera del scope de la clase a
    // todo lo que se incluya despues de este header en el mismo archivo,
    // rompiendo el aislamiento que se supone debe dar una clase). Es
    // pequeno (~350 bytes), no hace falta la maquinaria de portal_html.h
    // (esa SI merece gzip+PROGMEM por ser mucho mas grande y 100%
    // estatica).
    static constexpr const char* kPageStyle =
        "body{font-family:sans-serif;background:#111;color:#eee;margin:0;padding:16px}"
        "h1{font-size:1.2em}h2{font-size:1em;color:#ccc}"
        "a{color:#5af}"
        ".menu{display:flex;flex-direction:column;gap:8px;margin-top:16px}"
        ".menu a{padding:12px;background:#222;border-radius:6px;text-decoration:none}"
        "input,button{padding:8px;margin:4px 0;box-sizing:border-box;border-radius:6px;"
        "border:1px solid #444;background:#222;color:#eee;font-size:1em}"
        "input[type=text],input[type=number]{width:100%}"
        "button{background:#2ca75a;color:#000;font-weight:bold;border:none;cursor:pointer}"
        "button.danger{background:#c0392b;color:#fff}"
        "label{display:inline-block;margin-right:8px}"
        ".fgrid{display:flex;flex-wrap:wrap;gap:4px;margin:8px 0}"
        ".fchk{padding:4px 8px;background:#222;border-radius:4px;font-size:.85em}"
        ".fchk.on{background:#2ca75a;color:#000}"
        ".tbl{border-collapse:collapse;width:100%;font-size:.85em}"
        ".tbl th,.tbl td{border-bottom:1px solid #333;padding:6px;text-align:left}"
        ".hex{font-family:monospace}"
        ".status{color:#ccc}.hint{color:#888;font-size:.85em}"
        ".card{border:1px solid #333;border-radius:6px;padding:10px;margin:10px 0}";

    IWifiManager& wifi_;
    ICommandStationClient& station_;
    ISettingsStore& settings_;
    ISnifferLog& snifferLog_;
    Locomotive& loco_;
    Turnout* turnouts_;
    uint8_t turnoutCount_;
    ChangeLocoCallback onLocoChanged_;
    // Puntero+referencia (NO copia) al array global de main.cpp -- mismo
    // patron que turnouts_ (Turnout*): estado EN VIVO compartido, no una
    // copia que se quede obsoleta. signalCount_ es referencia (no valor)
    // porque, a diferencia de turnoutCount_ (fijo, definido en
    // main.cpp), anadir/borrar senales desde "/signals" SI cambia cuantas
    // hay -- necesita poder escribir el contador de main.cpp, no solo leerlo.
    ISettingsStore::Signal* signals_;
    uint8_t& signalCount_;
    ChangeApCredentialsCallback onApCredentialsChanged_;
    GetApSsidCallback getApSsid_;
    String authUser_;
    String authPassword_;

    DNSServer dnsServer_;
    ESP8266WebServer server_;
    String apIp_;
    bool captiveDnsActive_ = false;
    std::function<void(const String&, const String&)> onCredentialsSubmitted_;
};
