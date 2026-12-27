#pragma once

#include <Arduino.h>
#include <functional>

// ============================================================================
// ICaptivePortal (puerto / abstraccion)
//
// Abstrae el portal cautivo de configuracion WiFi: un servidor DNS (que
// responde con la IP del propio dispositivo a CUALQUIER dominio, truco
// estandar de "captive portal" para que el movil abra el formulario solo)
// mas un servidor HTTP que sirve ese formulario y recibe el SSID/password
// elegidos.
//
// Unico consumidor: app/WifiConnectionManager. La UI no conoce esta
// interfaz (el portal se usa desde el movil del usuario, no desde la
// pantalla del dispositivo).
//
// Implementacion concreta actual: infrastructure/network/EspCaptivePortal
// ============================================================================
class ICaptivePortal {
public:
    virtual ~ICaptivePortal() = default;

    // Arranca el servidor DNS+HTTP. 'apIp' es la IP del Access Point
    // (p.ej. "192.168.4.1", ver IWifiManager::apIp()) a la que se
    // redirige cualquier peticion DNS.
    virtual void begin(const String& apIp) = 0;

    // Detiene ambos servidores y libera los sockets.
    virtual void stop() = 0;

    // Debe llamarse en cada iteracion de loop() mientras el portal este
    // activo: atiende peticiones DNS y HTTP pendientes. NO BLOQUEA (usa
    // los metodos no bloqueantes de DNSServer/ESP8266WebServer).
    virtual void handleClient() = 0;

    // Se invoca cuando el usuario envia el formulario con SSID+password
    // (peticion POST /save). El callback debe devolver rapido: aqui solo
    // se guarda/inicia la conexion (WifiConnectionManager::addNetwork),
    // nunca se bloquea esperando el resultado.
    virtual void setOnCredentialsSubmitted(
        std::function<void(const String& ssid, const String& password)> callback) = 0;
};
