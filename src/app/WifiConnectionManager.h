#pragma once

#include <Arduino.h>
#include "../core/IWifiManager.h"
#include "../core/ISettingsStore.h"
#include "../core/IWebPanel.h"

// ============================================================================
// WifiConnectionManager
//
// Politica/orquestacion de conexion WiFi. Vive en app/ (no en core/ ni en
// infrastructure/) porque coordina VARIAS interfaces concretas
// (IWifiManager, ISettingsStore, IWebPanel) con logica de negocio
// propia del proyecto -- no es un puerto que otra implementacion vaya a
// sustituir, ni un detalle de un driver concreto. Es el unico sitio que
// decide "que hacer" con la conexion; main.cpp solo lo instancia y llama
// a begin()/update() cada loop().
//
// Politica:
//   1. Al arrancar, carga hasta kMaxSavedWifiNetworks redes guardadas
//      (ISettingsStore) y prueba la primera.
//   2. Si una red no conecta en kAttemptTimeoutMs, prueba la siguiente.
//   3. Si ninguna conecta (o no hay ninguna guardada), arranca el Access
//      Point + portal cautivo (modo AP_STA: sigue reintentando conectar
//      en segundo plano sin apagar el AP).
//   4. Si el usuario anade una red desde el portal (movil) o desde
//      WifiKeyboardScreen (pantalla del dispositivo), se guarda, se prueba
//      la primera, y si conecta se apaga el AP/portal automaticamente.
//   5. Si se pierde una conexion ya establecida, se reintenta desde la
//      primera red guardada (no se entra en AP inmediatamente: solo tras
//      agotar de nuevo todos los intentos).
//
// NADA de esto bloquea el hilo principal: connect()/AP ya son asincronos
// en IWifiManager, y update() solo consulta estado + gestiona timeouts
// via millis(), nunca delay().
// ============================================================================
class WifiConnectionManager {
public:
    enum class Mode { Connecting, Connected, ApPortal };

    WifiConnectionManager(IWifiManager& wifi, ISettingsStore& settings,
                            IWebPanel& webPanel, const String& apSsid,
                            const String& apPassword)
        : wifi_(wifi), settings_(settings), webPanel_(webPanel), apSsid_(apSsid),
          apPassword_(apPassword) {}

    void begin() {
        networkCount_ = settings_.loadWifiNetworks(networks_, kMaxSavedWifiNetworks);
        webPanel_.setOnCredentialsSubmitted(
            [this](const String& ssid, const String& password) {
                addNetwork(ssid, password);
            });

        // AP_PORTAL_SSID/PASSWORD del constructor (NetworkConfig.h) son
        // solo la SEMILLA del primer arranque -- si hay algo guardado en
        // LittleFS (configurado desde /wifi en EspWebPanel), tiene
        // prioridad. Mismo criterio que loadZ21HostIp en main.cpp.
        String savedApSsid, savedApPassword;
        if (settings_.loadApPortalCredentials(savedApSsid, savedApPassword)) {
            apSsid_ = savedApSsid;
            apPassword_ = savedApPassword;
        }

        if (networkCount_ == 0) {
            enterApMode();
        } else {
            tryNetwork(0);
        }
    }

    // Llamar en cada iteracion de loop(). No bloquea.
    void update() {
        switch (mode_) {
            case Mode::Connecting:
                if (wifi_.isConnected()) {
                    mode_ = Mode::Connected;
                } else if (millis() - attemptStartedAt_ > kAttemptTimeoutMs) {
                    tryNextOrAp();
                }
                break;

            case Mode::Connected:
                if (!wifi_.isConnected()) {
                    tryNetwork(0); // se perdio la conexion: reintentar desde la primera guardada
                }
                break;

            case Mode::ApPortal:
                // El servidor HTTP en si (webPanel_.handleClient()) lo
                // atiende main.cpp en TODA iteracion de loop() sin
                // condicion (ver IWebPanel.h): aqui solo se vigila si ya
                // hay conexion de estacion para poder apagar el AP.
                if (wifi_.isConnected()) {
                    // Una red anadida desde el portal (o el teclado en
                    // pantalla) conecto en segundo plano: ya no hace
                    // falta el AP.
                    mode_ = Mode::Connected;
                    webPanel_.disableCaptiveDns();
                    wifi_.stopAccessPoint();
                }
                break;
        }
    }

    // Guarda 'ssid'/'password' (si ya existia, se actualiza su password y
    // pasa a ser la primera en probarse) y lanza un intento de conexion
    // inmediato, sin bloquear. Llamado desde el callback del portal
    // cautivo y desde main.cpp al confirmar WifiKeyboardScreen.
    void addNetwork(const String& ssid, const String& password) {
        // Si ya estaba guardada, la quitamos de su posicion actual para
        // reinsertarla al frente (mas prioridad = se prueba antes).
        uint8_t existing = kMaxSavedWifiNetworks;
        for (uint8_t i = 0; i < networkCount_; ++i) {
            if (networks_[i].ssid == ssid) { existing = i; break; }
        }
        if (existing < networkCount_) {
            for (uint8_t i = existing; i > 0; --i) networks_[i] = networks_[i - 1];
        } else {
            // Nueva red: si ya hay kMaxSavedWifiNetworks, se descarta la
            // menos prioritaria (la ultima) para dejar hueco.
            uint8_t insertCount = networkCount_ < kMaxSavedWifiNetworks
                                       ? static_cast<uint8_t>(networkCount_ + 1)
                                       : kMaxSavedWifiNetworks;
            for (uint8_t i = insertCount - 1; i > 0; --i) networks_[i] = networks_[i - 1];
            networkCount_ = insertCount;
        }
        networks_[0].ssid = ssid;
        networks_[0].password = password;

        settings_.saveWifiNetworks(networks_, networkCount_);
        tryNetwork(0);
    }

    // Cambia y persiste las credenciales del AP de configuracion propio
    // (ver ISettingsStore::saveApPortalCredentials). Si el AP esta
    // ACTIVO ahora mismo (mode_ == ApPortal), se reinicia con las
    // credenciales nuevas de inmediato -- desconecta a quien estuviera
    // conectado al AP con las viejas, pero es el comportamiento honesto:
    // no tiene sentido decir "guardado" y seguir emitiendo el SSID/
    // password antiguos. Si el AP NO esta activo (caso normal: esto se
    // configura desde /wifi estando ya conectado a la red de casa), el
    // cambio simplemente queda listo para la proxima vez que haga falta
    // el AP (p.ej. si algun dia esa red deja de estar disponible).
    void setApCredentials(const String& ssid, const String& password) {
        apSsid_ = ssid;
        apPassword_ = password;
        settings_.saveApPortalCredentials(ssid, password);
        if (mode_ == Mode::ApPortal) {
            wifi_.stopAccessPoint();
            enterApMode();
        }
    }

    // Redes guardadas actualmente (para que SettingsScreen las liste, p.ej.
    // para permitir borrarlas -- ver docs/04-plan-de-desarrollo.md).
    uint8_t savedNetworks(WifiCredential* out, uint8_t maxCount) const {
        uint8_t n = networkCount_ < maxCount ? networkCount_ : maxCount;
        for (uint8_t i = 0; i < n; ++i) out[i] = networks_[i];
        return n;
    }

    Mode mode() const { return mode_; }
    bool isApActive() const { return mode_ == Mode::ApPortal; }

    // SSID actual del AP de configuracion (semilla o guardado, ver
    // begin()) -- para precargar el formulario de "/wifi" en
    // EspWebPanel. Sin getter de password a proposito: mismo criterio
    // que "/auth" (no se re-muestra una contrasena ya guardada en un
    // formulario HTML, ver handleAuthPage en EspWebPanel.h).
    const String& apSsid() const { return apSsid_; }

    // Texto corto para mostrar en SettingsScreen (detalle; StatusBar usa
    // su propio codigo de color+letra, mas compacto, ver ui/StatusBar.h).
    String statusText() const {
        switch (mode_) {
            case Mode::Connecting:
                return "Conectando a " + (currentIndex_ < networkCount_
                                               ? networks_[currentIndex_].ssid
                                               : String("")) + "...";
            case Mode::Connected:
                return "Conectado: " + wifi_.currentSsid() + " (" + wifi_.localIp() + ")";
            case Mode::ApPortal:
                return "Portal de configuracion activo: " + apSsid_ + " (" +
                       wifi_.apIp() + ")";
        }
        return "";
    }

private:
    void tryNetwork(uint8_t index) {
        if (index >= networkCount_) { enterApMode(); return; }
        currentIndex_ = index;
        mode_ = Mode::Connecting;
        attemptStartedAt_ = millis();
        wifi_.beginConnect(networks_[index].ssid, networks_[index].password);
    }

    void tryNextOrAp() {
        if (static_cast<uint8_t>(currentIndex_ + 1) < networkCount_) {
            tryNetwork(currentIndex_ + 1);
        } else {
            enterApMode();
        }
    }

    void enterApMode() {
        mode_ = Mode::ApPortal;
        wifi_.startAccessPoint(apSsid_, apPassword_);
        webPanel_.enableCaptiveDns(wifi_.apIp());
    }

    static constexpr unsigned long kAttemptTimeoutMs = 10000; // 10s por red antes de probar la siguiente

    IWifiManager& wifi_;
    ISettingsStore& settings_;
    IWebPanel& webPanel_;
    String apSsid_;
    String apPassword_;

    WifiCredential networks_[kMaxSavedWifiNetworks];
    uint8_t networkCount_ = 0;
    uint8_t currentIndex_ = 0;
    Mode mode_ = Mode::Connecting;
    unsigned long attemptStartedAt_ = 0;
};
