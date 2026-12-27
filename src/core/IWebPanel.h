#pragma once

#include <Arduino.h>
#include <functional>

// ============================================================================
// IWebPanel (puerto / abstraccion)
//
// Evolucion de lo que empezo siendo "solo" el portal cautivo de
// configuracion WiFi (antes ICaptivePortal): un servidor HTTP SIEMPRE
// activo (no solo durante el modo AP) que sirve, ademas del formulario de
// WiFi, control de la maqueta (locomotoras/desvios), un sniffer de
// trafico Z21 y la IP de la central -- todo lo que antes solo estaba
// disponible desde la pantalla tactil del dispositivo, ahora tambien
// desde cualquier navegador de la misma red (o del propio AP de
// configuracion).
//
// Dos responsabilidades con ciclos de vida DISTINTOS, por eso hay dos
// pares begin/enable en vez de uno:
//   - Servidor HTTP: arranca UNA VEZ en main.cpp::setup() y no se para
//     nunca (begin() + handleClient() en cada loop(), pase lo que pase
//     con el WiFi).
//   - Redireccion DNS "todo dominio apunta aqui" (el truco real de
//     "captive portal"): solo tiene sentido mientras el Access Point de
//     configuracion esta activo -- en la red WiFi normal del usuario
//     seria intrusivo y no serviria de nada (el dispositivo no controla
//     el DNS de esa red). app/WifiConnectionManager la enciende/apaga al
//     entrar/salir del modo AP con enableCaptiveDns()/disableCaptiveDns().
//
// Unicos consumidores: main.cpp (begin/handleClient, siempre) y
// app/WifiConnectionManager (enableCaptiveDns/disableCaptiveDns +
// setOnCredentialsSubmitted, solo durante el ciclo de vida del AP). La UI
// de la pantalla tactil no conoce esta interfaz.
//
// Implementacion concreta actual: infrastructure/network/EspWebPanel
// ============================================================================
class IWebPanel {
public:
    virtual ~IWebPanel() = default;

    // Arranca el servidor HTTP. Llamar UNA VEZ desde main.cpp::setup(),
    // independientemente de si hay WiFi conectado o no todavia (las
    // paginas que dependen de datos en vivo simplemente los mostraran
    // vacios/"desconectado" hasta que los haya).
    virtual void begin() = 0;

    // Debe llamarse en TODA iteracion de loop(), sin condicion (a
    // diferencia de la version "solo modo AP" anterior): atiende HTTP (y
    // DNS, si esta activo) pendientes. NO BLOQUEA.
    virtual void handleClient() = 0;

    // Activa la redireccion DNS "todo dominio responde con la IP del AP"
    // y hace que "/" muestre el formulario de WiFi por defecto (mismo
    // criterio que un portal cautivo movil: lo primero que se ve al
    // conectarse al AP es "configura tu red"). 'apIp' = IWifiManager::apIp().
    virtual void enableCaptiveDns(const String& apIp) = 0;

    // Desactiva la redireccion DNS y devuelve "/" al dashboard normal
    // (estado + enlaces a control/desvios/sniffer/ajustes). El servidor
    // HTTP en si SIGUE activo (ver begin()): solo se apaga el truco de
    // "todo dominio abre el formulario", que ya no aplica una vez hay una
    // red real conectada.
    virtual void disableCaptiveDns() = 0;

    // Se invoca cuando el usuario envia el formulario con SSID+password
    // (peticion POST /wifi/save). El callback debe devolver rapido: aqui
    // solo se guarda/inicia la conexion
    // (WifiConnectionManager::addNetwork), nunca se bloquea esperando el
    // resultado.
    virtual void setOnCredentialsSubmitted(
        std::function<void(const String& ssid, const String& password)> callback) = 0;
};
