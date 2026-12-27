#pragma once

#include <Arduino.h>

// ============================================================================
// WifiNetwork
//
// DTO minimo para reportar una red WiFi detectada en un escaneo. Vive en
// core/ (no en infrastructure/) porque es parte del contrato de
// IWifiManager, igual que LocoInfo lo es de ICommandStationClient.
// ============================================================================
struct WifiNetwork {
    String ssid;
    int32_t rssi = 0;       // dBm, mas cercano a 0 = mejor senal
    bool encrypted = false; // false = red abierta, no requiere contrasena
};

// ============================================================================
// WifiCredential
//
// Una red guardada (SSID + password) para reintento automatico. Se
// persisten hasta kMaxSavedNetworks entradas via
// ISettingsStore::saveWifiNetworks/loadWifiNetworks; ya NO hay
// credenciales hardcodeadas en NetworkConfig.h (salvo el AP de
// configuracion, ver AP_PORTAL_SSID/PASSWORD).
// ============================================================================
struct WifiCredential {
    String ssid;
    String password;
};
static constexpr uint8_t kMaxSavedWifiNetworks = 3;

// ============================================================================
// IWifiManager (puerto / abstraccion)
//
// Contrato para gestionar la conexion WiFi del dispositivo, incluido el modo
// Access Point del portal cautivo de configuracion. La UI y
// WifiConnectionManager (app/) solo conocen esta interfaz, nunca
// ESP8266WiFi directamente (Dependency Inversion Principle).
//
// IMPORTANTE: beginConnect() y startAccessPoint() son NO bloqueantes.
// A diferencia de una version anterior de esta interfaz, aqui no hay
// ningun metodo que duerma el hilo principal esperando una conexion: el
// estado se consulta en cada iteracion de loop() via isConnected(), y la
// orquestacion (reintentos, cuando pasar a modo AP) vive en
// app/WifiConnectionManager, no aqui.
//
// Implementacion concreta actual: infrastructure/network/EspWifiManager
// ============================================================================
class IWifiManager {
public:
    virtual ~IWifiManager() = default;

    // Inicializa el subsistema WiFi. No conecta ni arranca el AP todavia.
    virtual bool begin() = 0;

    // Escanea redes visibles (llamada BLOQUEANTE, tarda unos segundos: el
    // llamador debe pintar un mensaje de progreso ANTES de invocar este
    // metodo). Funciona tanto en modo estacion como con el AP activo
    // (modo combinado AP+STA, ver EspWifiManager::startAccessPoint).
    virtual uint8_t scanNetworks(WifiNetwork* results, uint8_t maxResults) = 0;

    // Inicia el intento de conexion a 'ssid'/'password' (vacio = red
    // abierta) y VUELVE INMEDIATAMENTE. El resultado se observa despues,
    // sondeando isConnected() en sucesivas llamadas.
    virtual void beginConnect(const String& ssid, const String& password) = 0;

    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;
    virtual String currentSsid() const = 0;
    virtual String localIp() const = 0; // "" si no hay conexion de estacion

    // Arranca el Access Point del portal cautivo de configuracion (modo
    // combinado AP+STA: no interrumpe un intento de conexion como
    // estacion que este en curso en paralelo). Devuelve false si el
    // hardware no pudo arrancar el AP.
    virtual bool startAccessPoint(const String& ssid, const String& password) = 0;
    virtual void stopAccessPoint() = 0;
    virtual bool isApActive() const = 0;
    virtual String apIp() const = 0; // "" si el AP no esta activo
};
