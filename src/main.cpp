// ============================================================================
// main.cpp - Raiz de composicion (Composition Root)
//
// Este es el UNICO archivo que conoce todas las clases concretas y las
// conecta entre si mediante inyeccion de dependencias por constructor.
// El resto del codigo (dominio, UI, casos de uso) solo conoce interfaces.
//
// WiFi: YA NO hay credenciales hardcodeadas de tu red. El unico dato de
// WiFi que sigue en src/config/NetworkConfig.h es el SSID/password del
// Access Point de configuracion (AP_PORTAL_SSID/PASSWORD). Las redes
// reales (hasta 3) se guardan en LittleFS desde Ajustes > WiFi (pantalla
// del dispositivo) o desde el portal cautivo (conectate al AP con tu
// movil y visita cualquier URL; ver app/WifiConnectionManager.h para la
// politica completa de reintentos/fallback a AP).
// ============================================================================

#include <Arduino.h>
#include <ESP8266WiFi.h>

#include "config/NetworkConfig.h"

#include "domain/Locomotive.h"
#include "domain/Turnout.h"

#include "infrastructure/network/WiFiUdpTransport.h"
#include "infrastructure/network/Z21Client.h"
#include "infrastructure/network/EspWifiManager.h"
#include "infrastructure/network/EspWebPanel.h"
#include "infrastructure/display/Ili9341Display.h"
#include "infrastructure/display/Xpt2046TouchInput.h"
#include "infrastructure/storage/LittleFsSettingsStore.h"
#include "infrastructure/diagnostics/RingBufferPacketSniffer.h"
#include "infrastructure/input/EspRotaryEncoderInput.h"
#include "infrastructure/input/EspEmergencyStopButton.h"

#include "app/WifiConnectionManager.h"

#include "ui/ScreenManager.h"
#include "ui/StatusBar.h"
#include "ui/screens/ThrottleScreen.h"
#include "ui/screens/FunctionsScreen.h"
#include "ui/screens/TurnoutScreen.h"
#include "ui/screens/LocoSelectScreen.h"
#include "ui/screens/SettingsScreen.h"
#include "ui/screens/WifiListScreen.h"
#include "ui/screens/WifiKeyboardScreen.h"
#include "ui/screens/TouchCalibrationScreen.h"
#include "ui/screens/Z21HostScreen.h"

// --- Infraestructura (implementaciones concretas de las interfaces) -------
WiFiUdpTransport udpTransport;
Z21Client z21Client(udpTransport, Z21_HOST_IP, Z21_UDP_PORT, Z21_LOCAL_PORT);

Ili9341Display display;
Xpt2046TouchInput touch;
EspWifiManager wifiManager;
LittleFsSettingsStore settingsStore;
RingBufferPacketSniffer snifferLog; // ver Z21Client::setSniffer() en setup()
EspRotaryEncoderInput rotaryEncoder(PIN_ENCODER_CLK, PIN_ENCODER_DT, PIN_ENCODER_BTN);
#ifdef ENABLE_ESTOP_BUTTON
EspEmergencyStopButton estopButton(PIN_ESTOP);
#endif

// --- Estado de dominio ------------------------------------------------------
Locomotive activeLoco(3); // direccion DCC de arranque, cambiar segun tu loco

constexpr uint8_t kTurnoutCount = 4;
Turnout turnouts[kTurnoutCount] = {
    Turnout(1, "Aguja 1"),
    Turnout(2, "Aguja 2"),
    Turnout(3, "Aguja 3"),
    Turnout(4, "Aguja 4"),
};

// A diferencia de turnouts[] (fijo, definido a mano arriba), las senales
// se gestionan en caliente desde "/signals" en EspWebPanel (anadir/
// renombrar/borrar/editar aspectos) -- por eso signalCount NO es
// constexpr: EspWebPanel lo recibe por REFERENCIA (ver su constructor)
// y lo modifica directamente cuando el usuario anade o borra una senal
// desde la web. Se rellena en setup() desde LittleFS
// (settingsStore.loadSignals()), igual que activeLoco/recentlocos.
ISettingsStore::Signal signals[ISettingsStore::kMaxSignals];
uint8_t signalCount = 0;

// Declarada aqui (antes de webPanel, que la necesita como
// EspWebPanel::ChangeLocoCallback) y DEFINIDA mas abajo, junto a
// onLocoAddressChosen(): cambia la locomotora
// activa, recuerda la direccion como "reciente" (ISettingsStore) y pide
// su estado real, exactamente lo mismo sea cual sea el ORIGEN de la
// eleccion (pantalla tactil via LocoSelectScreen+onLocoAddressChosen, o
// el panel web via /loco/save) -- una sola fuente de verdad para "que
// significa cambiar de locomotora", ver comentario junto a su definicion.
void selectLoco(uint16_t address);

// Mismo motivo/patron que selectLoco arriba: webPanel necesita estos dos
// como EspWebPanel::ChangeApCredentialsCallback/GetApSsidCallback, pero
// wifiConnectionManager (quien de verdad los resuelve) todavia no existe
// en este punto del archivo (se construye DESPUES de webPanel, ver mas
// abajo) -- funciones libres declaradas aqui, definidas tras
// wifiConnectionManager.
void changeApCredentials(const String& ssid, const String& password);
String getCurrentApSsid();

// EspWebPanel referencia activeLoco/turnouts/signals directamente (misma
// fuente de verdad que la pantalla tactil o, para signals, la unica
// fuente que hay -- ver comentario de cabecera de EspWebPanel.h): por
// eso se declara DESPUES del bloque "Estado de dominio" y no junto al
// resto de infraestructura de arriba -- el orden de inicializacion de
// globales en C++ sigue el orden del archivo, y guardar una referencia a
// un objeto que todavia no se ha construido seria un error sutil (aunque
// en la practica "funcione" porque aqui solo se copia la direccion, no
// se toca el contenido hasta mas tarde).
EspWebPanel webPanel(wifiManager, z21Client, settingsStore, snifferLog,
                      activeLoco, turnouts, kTurnoutCount, selectLoco,
                      signals, signalCount, changeApCredentials, getCurrentApSsid);

// Politica de conexion (reintentos + fallback a AP), ver app/WifiConnectionManager.h
WifiConnectionManager wifiConnectionManager(wifiManager, settingsStore, webPanel,
                                             AP_PORTAL_SSID, AP_PORTAL_PASSWORD);

// Definiciones de las dos funciones libres declaradas mas arriba (ver
// comentario ahi sobre el orden de construccion): ahora que
// wifiConnectionManager ya existe, simplemente delegan en ella.
void changeApCredentials(const String& ssid, const String& password) {
    wifiConnectionManager.setApCredentials(ssid, password);
}

String getCurrentApSsid() {
    return wifiConnectionManager.apSsid();
}


// --- UI ----------------------------------------------------------------
ScreenManager screenManager;
StatusBar statusBar(display, wifiConnectionManager, z21Client);

// Forward declarations para poder referenciarlas en las lambdas de navegacion
void goToThrottle();
void goToFunctions();
void goToTurnouts();
void goToLocoSelect();
void goToSettings();
void goToWifiList();
void goToWifiKeyboard(const String& ssid, bool encrypted);
void goToTouchCalibration();
void goToZ21Host();
void onLocoAddressChosen(uint16_t address);
void onWifiNetworkChosen(const String& ssid, bool encrypted);
void onWifiPasswordConfirmed(const String& ssid, const String& password);
void onTouchCalibrationFinished(const TouchCalibration& calibration);
void onZ21HostConfirmed(const String& ip);

ThrottleScreen throttleScreen(display, z21Client, activeLoco, goToFunctions,
                                goToTurnouts, goToLocoSelect, goToSettings);
FunctionsScreen functionsScreen(display, z21Client, activeLoco, goToThrottle);
TurnoutScreen turnoutScreen(display, z21Client, turnouts, kTurnoutCount,
                              goToThrottle);
LocoSelectScreen locoSelectScreen(display, settingsStore, onLocoAddressChosen,
                                    goToThrottle);
SettingsScreen settingsScreen(display, wifiConnectionManager, z21Client,
                               goToWifiList, goToTouchCalibration,
                               goToZ21Host, goToThrottle);
WifiListScreen wifiListScreen(display, wifiManager, onWifiNetworkChosen,
                               goToSettings);
WifiKeyboardScreen wifiKeyboardScreen(display, onWifiPasswordConfirmed,
                                       goToWifiList);
TouchCalibrationScreen touchCalibrationScreen(display, touch,
                                               onTouchCalibrationFinished,
                                               goToSettings);
Z21HostScreen z21HostScreen(display, z21Client, onZ21HostConfirmed, goToSettings);

// Centraliza el cambio de pantalla: ScreenManager::switchTo() ya llama a
// onEnter() (que hace display_.clear()), y ese clear() borraria los chips
// de StatusBar si no se fuerza su repintado justo despues. Mantener este
// envoltorio en vez de llamar a screenManager.switchTo() directamente evita
// que cada goToXxx() tenga que acordarse de StatusBar por su cuenta.
void switchScreen(IScreen& screen) {
    screenManager.switchTo(screen);
    statusBar.forceRedraw();
}

void goToThrottle()   { switchScreen(throttleScreen); }
void goToFunctions()  { switchScreen(functionsScreen); }
void goToTurnouts()   { switchScreen(turnoutScreen); }
void goToLocoSelect() { switchScreen(locoSelectScreen); }
void goToSettings()   { switchScreen(settingsScreen); }
void goToWifiList()   { switchScreen(wifiListScreen); }

void goToWifiKeyboard(const String& ssid, bool encrypted) {
    wifiKeyboardScreen.setTargetNetwork(ssid, encrypted);
    switchScreen(wifiKeyboardScreen);
}

void goToTouchCalibration() { switchScreen(touchCalibrationScreen); }
void goToZ21Host() { switchScreen(z21HostScreen); }

void onLocoAddressChosen(uint16_t address) {
    selectLoco(address);
    goToThrottle();
}

// Cambia la locomotora activa: recuerda 'address' como "reciente"
// (mantiene ISettingsStore::kMaxRecentLocos direcciones, mas reciente
// primero, sin duplicados -- si ya estaba en la lista se quita de su
// posicion vieja antes de reinsertarla en el 0, igual que el historial
// de llamadas de un telefono), actualiza el estado local y pide el
// estado real a la central. Un unico sitio para "que significa cambiar
// de locomotora": lo llaman tanto onLocoAddressChosen() (pantalla
// tactil, ver arriba) como EspWebPanel via el callback pasado en su
// constructor ("/loco/save") -- ninguno de los dos duplica esta logica.
// Declarada arriba (antes de construir webPanel), definida aqui.
void selectLoco(uint16_t address) {
    uint16_t current[ISettingsStore::kMaxRecentLocos];
    uint8_t currentCount = settingsStore.loadRecentLocos(current);

    uint16_t updated[ISettingsStore::kMaxRecentLocos];
    uint8_t updatedCount = 0;
    updated[updatedCount++] = address;
    for (uint8_t i = 0; i < currentCount && updatedCount < ISettingsStore::kMaxRecentLocos; ++i) {
        if (current[i] != address) {
            updated[updatedCount++] = current[i];
        }
    }
    settingsStore.saveRecentLocos(updated, updatedCount);

    activeLoco = Locomotive(address); // no arrastrar funciones/direccion de otra locomotora
    if (screenManager.current() == &throttleScreen) throttleScreen.refreshCurrentState();
    z21Client.requestLocoInfo(address); // pide y "suscribe" el estado real
}

// Redes abiertas (encrypted=false) no necesitan pedir contrasena: se
// guardan y conectan directamente sin pasar por el teclado.
void onWifiNetworkChosen(const String& ssid, bool encrypted) {
    if (!encrypted) {
        onWifiPasswordConfirmed(ssid, "");
        return;
    }
    goToWifiKeyboard(ssid, encrypted);
}

// NO BLOQUEA: WifiConnectionManager::addNetwork() guarda la red y lanza el
// intento de conexion en segundo plano (ver app/WifiConnectionManager.h).
// La pantalla vuelve a Ajustes de inmediato; el resultado se ve ahi mismo
// (fila WiFi) o en la barra de estado, sin congelar la UI mientras tanto.
void onWifiPasswordConfirmed(const String& ssid, const String& password) {
    wifiConnectionManager.addNetwork(ssid, password);
    goToSettings();
}

void onTouchCalibrationFinished(const TouchCalibration& calibration) {
    settingsStore.saveTouchCalibration(calibration);
}

// Aplica la nueva IP de inmediato (setHost() no reconecta nada por si
// mismo: Z21Client simplemente envia los siguientes paquetes a la IP
// nueva) y la persiste para que sobreviva a un reinicio. Util para
// apuntar a una Z21 simulada cuya IP cambia entre sesiones de pruebas.
void onZ21HostConfirmed(const String& ip) {
    z21Client.setHost(ip, Z21_UDP_PORT);
    settingsStore.saveZ21HostIp(ip);
    goToSettings();
}

// Se invoca de forma asincrona cuando llega un LAN_X_LOCO_INFO (respuesta a
// requestLocoInfo, o notificacion espontanea porque otro throttle/handset
// movio la misma loco). Mantiene Locomotive y la UI sincronizados.
void onLocoInfoReceived(const LocoInfo& info) {
    if (info.address != activeLoco.address()) return;

    activeLoco.setSpeedStep(info.speedStep);
    activeLoco.setDirection(info.direction);
    for (uint8_t i = 0; i < Locomotive::kFunctionCount &&
                         i < LocoInfo::kFunctionCount; ++i) {
        activeLoco.setFunction(i, info.functions[i]);
    }

    // Solo repintar si la pantalla de throttle es la que esta visible.
    if (screenManager.current() == &throttleScreen) {
        throttleScreen.refreshFromStation(info);
    }
}

// Se invoca de forma asincrona cuando llega un LAN_X_TURNOUT_INFO: respuesta
// a un toque propio en TurnoutScreen, o notificacion porque otro cliente
// (app oficial, JMRI, otro throttle) movio el mismo desvio. Mismo patron que
// onLocoInfoReceived: solo repinta si la pantalla de desvios es la visible.
void onTurnoutInfoReceived(const TurnoutInfo& info) {
    if (info.known) {
        for (uint8_t i = 0; i < kTurnoutCount; ++i) {
            if (turnouts[i].address() == info.address) turnouts[i].setState(info.state);
        }
        if (screenManager.current() == &turnoutScreen) turnoutScreen.refreshFromStation(info);
    }

    // Senales Kind::Simple comparten protocolo con los desvios (mismo
    // LAN_X_TURNOUT_INFO), asi que tambien se actualizan aqui -- a
    // diferencia de lo anterior, esto NO depende de que pantalla este
    // activa (no hay pantalla tactil para senales, solo EspWebPanel, y
    // una peticion HTTP no tiene "pantalla actual" que consultar).
    if (!info.known) return; // NotSwitched/Invalid: sin posicion fiable, no tocar nada
    for (uint8_t i = 0; i < signalCount; ++i) {
        if (signals[i].kind == ISettingsStore::Signal::Kind::Simple &&
            signals[i].address == info.address) {
            signals[i].currentAspectValue =
                (info.state == TurnoutState::Diverging) ? 1 : 0; // ver handleSignalsControl
            signals[i].currentAspectKnown = true;
            break;
        }
    }
}

// LAN_X_EXT_ACCESSORY_INFO: equivalente a onTurnoutInfoReceived() pero
// para senales Kind::Extended (aspectos libres, no solo 2 estados). Sin
// condicion de pantalla activa, mismo motivo que arriba.
void onExtAccessoryInfoReceived(const ExtAccessoryInfo& info) {
    if (!info.valid) return; // Status=Data Unknown, ver ExtAccessoryInfo
    for (uint8_t i = 0; i < signalCount; ++i) {
        if (signals[i].kind == ISettingsStore::Signal::Kind::Extended &&
            signals[i].address == info.rawAddress) {
            signals[i].currentAspectValue = info.aspectValue;
            signals[i].currentAspectKnown = true;
            break;
        }
    }
}

// LAN_X_BC_TRACK_POWER_OFF/ON: cambia el estado de TODA la via, lo dispare
// quien lo dispare (este throttle, otro cliente, o la MultiMaus). De
// momento solo se traza por Serial -- no hay todavia un indicador visual
// de track power/e-stop en la UI (ver docs/04-plan-de-desarrollo.md);
// cuando lo haya, este es el sitio donde engancharlo.
void onTrackPowerChanged(bool on) {
#ifdef SERIAL_DEBUG
    Serial.print("Track power: ");
    Serial.println(on ? "ON" : "OFF");
#endif
}

// LAN_X_BC_STOPPED: parada de emergencia global disparada por cualquier
// origen. Mismo motivo que onTrackPowerChanged: de momento solo traza.
void onEmergencyStopped() {
    activeLoco.emergencyStop();
    if (screenManager.current() == &throttleScreen) throttleScreen.refreshCurrentState();
#ifdef SERIAL_DEBUG
    Serial.println("*** PARADA DE EMERGENCIA (via LAN, origen externo) ***");
#endif
}

void setup() {
#ifdef SERIAL_DEBUG
    // SOLO si PinConfig.h define SERIAL_DEBUG: comparte pines con el
    // encoder (ver comentario junto a PIN_ENCODER_DT/BTN), asi que con
    // el encoder cableado como siempre esto se queda sin compilar.
    Serial.begin(115200);
    delay(200);
#endif

    settingsStore.begin();

    wifiManager.begin();
    wifiConnectionManager.begin(); // NO bloquea: prueba redes guardadas o arranca el AP en segundo plano

    display.begin();
    touch.begin();
    rotaryEncoder.begin();
#ifdef ENABLE_ESTOP_BUTTON
    estopButton.begin();
#endif

    // Aplica la calibracion de touch guardada (si existe); si es el primer
    // arranque, touch.calibration() conserva la semilla de PinConfig.h.
    // hasTouchCalibration se reutiliza mas abajo (final de setup()) para
    // decidir la pantalla inicial -- ver ese comentario.
    TouchCalibration savedCalibration;
    bool hasTouchCalibration = settingsStore.loadTouchCalibration(savedCalibration);
    if (hasTouchCalibration) {
        touch.setCalibration(savedCalibration);
#ifdef SERIAL_DEBUG
        Serial.println("Calibracion de touch cargada desde LittleFS.");
#endif
    }

    z21Client.setLocoInfoCallback(onLocoInfoReceived);
    z21Client.setTurnoutInfoCallback(onTurnoutInfoReceived);
    z21Client.setExtAccessoryInfoCallback(onExtAccessoryInfoReceived);
    z21Client.setTrackPowerCallback(onTrackPowerChanged);
    z21Client.setEmergencyStoppedCallback(onEmergencyStopped);
    z21Client.setSniffer(snifferLog); // ver /sniffer en EspWebPanel

    // Senales guardadas (si las hay); primer arranque = signalCount 0,
    // "/signals" empieza vacio (igual que favoritos/recientes).
    signalCount = settingsStore.loadSignals(signals);

    // Aplica IP/puerto de la central guardados (si existen); si es el
    // primer arranque, z21Client conserva la semilla de NetworkConfig.h
    // (Z21_HOST_IP/Z21_UDP_PORT) pasada en su constructor. Se cargan como
    // PAR porque z21Client.setHost() necesita los dos a la vez, aunque se
    // guarden en dos ficheros separados (ver ISettingsStore, motivo ahi).
    String savedZ21Host;
    bool hostChanged = settingsStore.loadZ21HostIp(savedZ21Host);
    String effectiveIp = hostChanged ? savedZ21Host : z21Client.hostIp();

    uint16_t savedZ21Port = 0;
    bool portChanged = settingsStore.loadZ21HostPort(savedZ21Port);
    uint16_t effectivePort = portChanged ? savedZ21Port : z21Client.hostPort();

    if (hostChanged || portChanged) {
        z21Client.setHost(effectiveIp, effectivePort);
#ifdef SERIAL_DEBUG
        Serial.print("Central Z21 cargada desde LittleFS: ");
        Serial.print(effectiveIp);
        Serial.print(":");
        Serial.println(effectivePort);
#endif
    }

#ifdef SERIAL_DEBUG
    if (z21Client.begin()) {
        Serial.println("Cliente Z21 inicializado.");
    } else {
        Serial.println("ERROR al inicializar el cliente Z21 (UDP).");
    }
#else
    z21Client.begin();
#endif

    // Arranca UNA VEZ, independientemente del estado del WiFi (ver
    // IWebPanel.h): si no hay red todavia, solo respondera en el AP de
    // configuracion; en cuanto haya conexion de estacion, las mismas
    // paginas (control, desvios, sniffer, ajustes) quedan disponibles
    // tambien en la IP de esa red.
    webPanel.begin();

    // La pantalla arranca de inmediato, sin esperar a que el WiFi conecte:
    // wifiConnectionManager.update() (en loop()) sigue progresando en
    // segundo plano y StatusBar refleja el estado en tiempo real.
    //
    // EXCEPCION: si NUNCA se ha calibrado el touch (primer arranque de
    // verdad, hasTouchCalibration=false), se arranca DIRECTAMENTE en
    // TouchCalibrationScreen en vez de ThrottleScreen. Motivo: el encoder
    // de ThrottleScreen esta 100% dedicado a velocidad/E-stop (ver
    // ThrottleScreen::onEncoderRotate/onEncoderButton), NO navega a otras
    // pantallas -- si el touch esta sin calibrar (tipicamente muy
    // desviado, cualquier toque cae en un sitio distinto al esperado) no
    // hay NINGUNA forma de llegar a Ajustes > Calibrar pantalla desde
    // ThrottleScreen. TouchCalibrationScreen en cambio funciona bien
    // desde el primer toque sin calibrar (usa point.rawX/rawY, no
    // point.x/point.y, ver su comentario de cabecera), asi que es la
    // unica pantalla segura para arrancar en una unidad nueva.
    if (hasTouchCalibration) {
        goToThrottle();
    } else {
        goToTouchCalibration();
    }
    z21Client.requestLocoInfo(activeLoco.address()); // sincroniza estado inicial (efectivo en cuanto haya IP)
}

void loop() {
    // Lo PRIMERO de todo, antes que WiFi/UDP/pantalla/lo que sea: ver
    // IEmergencyStopButton.h y EspEmergencyStopButton.h sobre por que la
    // ISR solo pone una bandera (no puede mandar UDP desde ahi) y por
    // que esto se consume aqui y no a traves de ScreenManager -- la seta
    // debe funcionar sea cual sea la pantalla activa, sin depender de
    // que IScreen concreto este montado en pantalla.
    // ENABLE_ESTOP_BUTTON (PinConfig.h): hardware opcional, ver ahi.
#ifdef ENABLE_ESTOP_BUTTON
    if (estopButton.consumeTriggered()) {
        z21Client.emergencyStopAll();
    }
#endif

    wifiConnectionManager.update(); // no bloqueante: reintentos, timeouts, portal AP
    webPanel.handleClient(); // SIEMPRE, no solo en modo AP (ver IWebPanel.h)
    z21Client.poll();
    screenManager.update();

    // StatusBar se suspende durante el asistente de calibracion: su chip
    // ocupa la esquina superior derecha, justo donde cae una de las cuatro
    // dianas de TouchCalibrationScreen (ver comentario en esa clase).
    if (screenManager.current() != &touchCalibrationScreen) {
        statusBar.update();
    }

    TouchPoint point = touch.read();
    if (point.pressed) {
        screenManager.handleTouch(point);
        delay(150); // debounce simple para evitar multiples toques por contacto
    }

    // Sin delay propio: a diferencia del touch, el debounce del boton ya
    // lo hace EspRotaryEncoderInput::pollButton() por tiempo (30ms) y el
    // giro se decodifica por interrupcion (ver esa clase) -- llamar aqui
    // sin condicion, cada vuelta de loop(), no reintroduce el problema
    // que el delay(150) de arriba evita para el touch.
    screenManager.handleEncoder(rotaryEncoder.read());
}
