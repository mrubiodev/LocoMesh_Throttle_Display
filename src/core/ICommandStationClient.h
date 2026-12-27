#pragma once

#include <Arduino.h>
#include <functional>
#include "../domain/Direction.h" // Direction, TurnoutState

// ============================================================================
// LocoInfo
//
// DTO (Data Transfer Object) minimo para reportar el estado de una loco tal
// como lo informa la central. Vive en core/ (no en domain/) porque es un
// contrato de la interfaz ICommandStationClient, no una entidad de dominio:
// domain/Locomotive decide como (y si) incorporar estos datos a su estado.
// ============================================================================
struct LocoInfo {
    static constexpr uint8_t kFunctionCount = 29; // F0..F28

    uint16_t address = 0;
    uint8_t speedStep = 0;
    Direction direction = Direction::Forward;
    bool functions[kFunctionCount] = {};
    bool busyByOtherController = false; // bit "B" del protocolo Z21 (otro throttle la controla)
};

// ============================================================================
// TurnoutInfo
//
// DTO para reportar el estado de un desvio tal como lo informa la central
// (LAN_X_TURNOUT_INFO, respuesta o broadcast espontaneo tras un SET_TURNOUT
// de OTRO cliente). Igual que LocoInfo, vive en core/ por ser el contrato
// de la interfaz, no una entidad de dominio.
// ============================================================================
struct TurnoutInfo {
    uint16_t address = 0;
    TurnoutState state = TurnoutState::Straight;
    // false si la central aun no reporta una posicion fiable para esta
    // direccion: "NotSwitched" (ZZ=00, aun no conmutado desde el arranque
    // de la central) o "Invalid" (ZZ=11, ambas salidas activas a la vez -
    // normalmente un fallo de cableado). El llamador debe ignorar 'state'
    // cuando known=false, no asumir Straight por el valor por defecto.
    bool known = false;
};

// ============================================================================
// ExtAccessoryInfo
//
// DTO para reportar el estado de un accesorio EXTENDIDO (senal multiaspecto
// u otro decodificador que hable "extended accessory decoder package
// format" segun RCN-213, LAN_X_EXT_ACCESSORY_INFO). A diferencia de
// TurnoutInfo (2 estados fijos), aspectValue es libre (0-255): el
// significado de cada valor depende del decodificador concreto, ver
// ISettingsStore::Signal.
// ============================================================================
struct ExtAccessoryInfo {
    uint16_t rawAddress = 0;
    uint8_t aspectValue = 0;
    // false si la central reporta el aspecto como "desconocido" (Status=
    // 0xFF, p.ej. justo tras arrancar, antes de que nadie haya mandado ni
    // consultado nada para esta direccion) -- mismo espiritu que
    // TurnoutInfo::known, el llamador debe ignorar aspectValue si esto es
    // false.
    bool valid = false;
};

// ============================================================================
// ICommandStationClient (puerto / abstraccion)
//
// Contrato que debe cumplir cualquier cliente de central de comandos DCC,
// sea Z21, DCC-EX nativo, XpressNet, etc. La capa de UI y de aplicacion
// SOLO conocen esta interfaz (Dependency Inversion Principle): no dependen
// de detalles de UDP ni del formato binario de ningun protocolo concreto.
//
// Implementacion concreta actual: infrastructure/network/Z21Client
// ============================================================================
class ICommandStationClient {
public:
    using LocoInfoCallback = std::function<void(const LocoInfo&)>;
    using TurnoutInfoCallback = std::function<void(const TurnoutInfo&)>;
    // Ver ExtAccessoryInfo arriba (senales multiaspecto y otros accesorios
    // extendidos, distinto de TurnoutInfoCallback/desvios simples).
    using ExtAccessoryInfoCallback = std::function<void(const ExtAccessoryInfo&)>;
    // true=via con corriente (ON), false=via cortada (OFF). Llega como
    // broadcast (LAN_X_BC_TRACK_POWER_OFF/ON) sin que este cliente lo pida,
    // cuando cambia el estado por CUALQUIER via (otro cliente, la
    // MultiMaus, o el propio servidor).
    using TrackPowerCallback = std::function<void(bool on)>;
    // LAN_X_BC_STOPPED: parada de emergencia GLOBAL disparada por otro
    // cliente, la MultiMaus, o el boton fisico de e-stop del servidor.
    // Sin direccion ni mas datos -- a diferencia de TrackPowerCallback,
    // esto no es un estado persistente que se pueda consultar despues,
    // es una notificacion puntual ("acaba de saltar el e-stop").
    using EmergencyStoppedCallback = std::function<void()>;

    virtual ~ICommandStationClient() = default;

    // Ciclo de vida
    virtual bool begin() = 0;                 // conecta/inicializa
    virtual void poll() = 0;                  // procesar paquetes entrantes, keep-alive
    virtual bool isConnected() const = 0;

    // Control de locomotoras
    virtual void setLocoSpeed(uint16_t locoAddress, uint8_t speedStep,
                               Direction direction) = 0;
    virtual void setLocoFunction(uint16_t locoAddress, uint8_t functionIndex,
                                  bool on) = 0;
    virtual void emergencyStopLoco(uint16_t locoAddress, Direction direction = Direction::Forward) = 0;

    // Solicita el estado actual de una loco a la central y de paso se
    // "suscribe" a sus cambios futuros (ver LAN_X_GET_LOCO_INFO). La
    // respuesta llega de forma asincrona a traves del callback registrado
    // con setLocoInfoCallback().
    virtual void requestLocoInfo(uint16_t locoAddress) = 0;

    // Registra el callback que se invoca cada vez que llega un LAN_X_LOCO_INFO
    // (respuesta a requestLocoInfo, o notificacion espontanea porque otro
    // throttle/handset movio la misma loco). Un unico callback es suficiente
    // para el alcance actual del proyecto (ver AGENT.md, pendiente: soporte
    // multi-loco si hiciera falta un dispatcher con varios listeners).
    virtual void setLocoInfoCallback(LocoInfoCallback callback) = 0;

    // Control de desvios / accesorios
    virtual void setTurnout(uint16_t turnoutAddress, bool diverging) = 0;

    // Registra el callback que se invoca cada vez que llega un
    // LAN_X_TURNOUT_INFO (respuesta a un SET_TURNOUT propio, o notificacion
    // espontanea porque otro cliente movio el mismo desvio). Igual que
    // LocoInfoCallback, un unico callback es suficiente para el alcance
    // actual del proyecto.
    virtual void setTurnoutInfoCallback(TurnoutInfoCallback callback) = 0;

    // Control de accesorios EXTENDIDOS (senales multiaspecto u otros, ver
    // ExtAccessoryInfo): envia un aspecto (0-255) a un decodificador
    // "extended accessory" segun RCN-213 (LAN_X_SET_EXT_ACCESSORY). A
    // diferencia de setTurnout() (2 estados fijos), el significado de
    // aspectValue lo decide quien llama (ver ISettingsStore::Signal).
    virtual void setExtAccessory(uint16_t rawAddress, uint8_t aspectValue) = 0;

    // Sondea el ultimo aspecto conocido de un accesorio extendido y de
    // paso se "suscribe" a sus cambios futuros, igual que
    // requestLocoInfo()/setTurnout() -- la respuesta (o notificacion
    // espontanea si otro cliente lo cambia) llega via
    // ExtAccessoryInfoCallback.
    virtual void requestExtAccessoryInfo(uint16_t rawAddress) = 0;

    // Registra el callback que se invoca cada vez que llega un
    // LAN_X_EXT_ACCESSORY_INFO (respuesta a requestExtAccessoryInfo() o
    // setExtAccessory() propios, o notificacion espontanea porque otro
    // cliente cambio el mismo accesorio). Un unico callback, mismo
    // criterio que LocoInfoCallback/TurnoutInfoCallback.
    virtual void setExtAccessoryInfoCallback(ExtAccessoryInfoCallback callback) = 0;

    // Parada de emergencia global de toda la via (LAN_X_SET_STOP)
    virtual void emergencyStopAll() = 0;

    // Encender / apagar la via (track power)
    virtual void setTrackPower(bool on) = 0;

    // Registra el callback que se invoca cuando CAMBIA el estado de la via
    // (LAN_X_BC_TRACK_POWER_OFF/ON), sea o no por una accion de este cliente.
    virtual void setTrackPowerCallback(TrackPowerCallback callback) = 0;

    // Registra el callback que se invoca cuando llega LAN_X_BC_STOPPED
    // (parada de emergencia disparada por CUALQUIER origen).
    virtual void setEmergencyStoppedCallback(EmergencyStoppedCallback callback) = 0;

    // Cambia el host/puerto de la central en caliente (p.ej. desde
    // Ajustes > Central Z21), sin reiniciar el dispositivo ni depender de
    // una IP fija grabada en NetworkConfig.h. Util para apuntar a una Z21
    // simulada (DCC-EX en modo Z21, o similar) cuya IP puede cambiar entre
    // sesiones de pruebas.
    virtual void setHost(const String& ip, uint16_t port) = 0;
    virtual String hostIp() const = 0;
    virtual uint16_t hostPort() const = 0;
};
