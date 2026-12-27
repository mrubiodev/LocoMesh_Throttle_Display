#pragma once

#include <Arduino.h>
#include "ITouchInput.h"  // TouchCalibration
#include "IWifiManager.h" // WifiCredential, kMaxSavedWifiNetworks

// ============================================================================
// ISettingsStore (puerto / abstraccion)
//
// Contrato para persistir ajustes del dispositivo que deben sobrevivir a un
// reinicio: calibracion de touch y hasta kMaxSavedWifiNetworks redes WiFi
// (SSID+password) guardadas por el usuario. La UI y
// app/WifiConnectionManager solo conocen esta interfaz, nunca LittleFS
// directamente (Dependency Inversion Principle).
//
// Implementacion concreta actual: infrastructure/storage/LittleFsSettingsStore
// ============================================================================
class ISettingsStore {
public:
    virtual ~ISettingsStore() = default;

    // Inicializa el almacen subyacente (monta el sistema de ficheros).
    // Debe llamarse una vez, antes de cualquier load/save.
    virtual bool begin() = 0;

    // Devuelve true y rellena 'out' si habia una calibracion guardada.
    // Devuelve false si no existe (primer arranque): en ese caso el
    // llamador debe conservar los valores por defecto/PinConfig.h de
    // TouchCalibration.
    virtual bool loadTouchCalibration(TouchCalibration& out) = 0;
    virtual bool saveTouchCalibration(const TouchCalibration& calibration) = 0;

    // Borra la calibracion guardada (si la habia). Pensado para
    // "/calibration/reset" en EspWebPanel: forzar que el PROXIMO
    // arranque vaya directo a TouchCalibrationScreen (ver
    // main.cpp::setup(), hasTouchCalibration) sin depender de que el
    // touch fisico funcione lo bastante bien para navegar hasta
    // Ajustes > Calibrar pantalla por si solo -- si la pantalla no va
    // nada bien, esta es la via de escape desde el movil/PC. No hace
    // nada por si sola aparte de borrar el fichero: quien la llama es
    // responsable de reiniciar el dispositivo despues (el cambio no
    // tiene efecto hasta el proximo arranque).
    virtual bool clearTouchCalibration() = 0;

    // Carga hasta kMaxSavedWifiNetworks redes guardadas en 'out' (el
    // llamador debe reservar al menos kMaxSavedWifiNetworks elementos).
    // Devuelve cuantas se cargaron (0 en el primer arranque, sin redes
    // guardadas todavia: en ese caso el dispositivo debe arrancar
    // directamente el portal cautivo, ver app/WifiConnectionManager).
    virtual uint8_t loadWifiNetworks(WifiCredential* out, uint8_t maxCount) = 0;

    // Persiste la lista completa de redes (sustituye lo que hubiera
    // guardado). 'count' no debe superar kMaxSavedWifiNetworks.
    virtual bool saveWifiNetworks(const WifiCredential* networks, uint8_t count) = 0;

    // Devuelve true y rellena 'out' si habia una IP de central Z21
    // guardada (p.ej. elegida por el usuario desde Ajustes > Central Z21,
    // util para apuntar a una Z21 simulada cuya IP cambia entre sesiones).
    // Devuelve false si no existe (primer arranque): en ese caso el
    // llamador debe recurrir a Z21_HOST_IP de NetworkConfig.h.
    virtual bool loadZ21HostIp(String& out) = 0;
    virtual bool saveZ21HostIp(const String& ip) = 0;

    // Igual que loadZ21HostIp/saveZ21HostIp pero para el PUERTO UDP de la
    // central (normalmente 21105, el estandar del protocolo LAN Z21 --
    // pero algunos simuladores como DCC-EX en modo Z21 permiten
    // configurar otro). Separado de la IP a proposito: son dos ficheros
    // distintos en vez de uno combinado "ip:puerto" para no tener que
    // parsear ni migrar el formato de /z21host.cfg, que ya existia antes
    // de esto y solo guardaba la IP.
    virtual bool loadZ21HostPort(uint16_t& out) = 0;
    virtual bool saveZ21HostPort(uint16_t port) = 0;

    // Credenciales del Access Point de configuracion propio (el que crea
    // el dispositivo cuando no logra conectar a ninguna red guardada,
    // ver WifiConnectionManager). Mismo criterio que Z21_HOST_IP:
    // AP_PORTAL_SSID/PASSWORD en NetworkConfig.h son solo la SEMILLA del
    // primer arranque; si hay algo guardado aqui, tiene prioridad y ya
    // no hace falta recompilar para cambiarlas. Se configuran desde
    // "/wifi" en EspWebPanel -- IMPORTANTE: solo alcanzables mientras se
    // esta conectado a una red normal (o ya dentro del propio AP con las
    // credenciales VIEJAS): cambiar esto no tiene efecto hasta la
    // proxima vez que el dispositivo necesite levantar el AP, ver
    // WifiConnectionManager::setApCredentials().
    virtual bool loadApPortalCredentials(String& ssid, String& password) = 0;
    virtual bool saveApPortalCredentials(const String& ssid, const String& password) = 0;

    // Devuelve true y rellena 'user'/'password' si hay credenciales de
    // autenticacion del panel web guardadas (configuradas por el usuario
    // desde /auth, ver EspWebPanel). Devuelve false si no hay nada
    // guardado (primer arranque, o tras desactivarla explicitamente): en
    // ese caso el panel web queda ABIERTO, sin autenticacion -- no hay
    // ningun default hardcodeado en el firmware, a diferencia de
    // Z21_HOST_IP/AP_PORTAL_PASSWORD (esos siguen en NetworkConfig.h
    // porque hacen falta ANTES de poder navegar a ningun sitio; la
    // autenticacion del panel es al reves: solo tiene sentido una vez que
    // el propio usuario, ya con el panel delante, decide ponerla).
    virtual bool loadWebAuth(String& user, String& password) = 0;

    // Persiste las credenciales. 'password' vacio DESACTIVA la
    // autenticacion (equivalente a borrar lo guardado): mismo criterio
    // que AP_PORTAL_PASSWORD="" para el AP de configuracion.
    virtual bool saveWebAuth(const String& user, const String& password) = 0;

    // Direcciones de las ultimas locomotoras seleccionadas, mas reciente
    // primero. Devuelve cuantas hay guardadas (0 en el primer arranque,
    // no es un error: LocoSelectScreen simplemente empieza en modo
    // teclado). 'out' debe tener espacio para kMaxRecentLocos elementos,
    // index 0 = la usada mas recientemente.
    //
    // Puesto a proposito bajo (4): tiene que caber sin scroll en la lista
    // de LocoSelectScreen (240x320) junto con "+ Nueva direccion" y
    // "Volver" -- ver el calculo exacto de filas en LocoSelectScreen.h.
    static constexpr uint8_t kMaxRecentLocos = 4;

    virtual uint8_t loadRecentLocos(uint16_t* out) = 0;

    // Persiste la lista COMPLETA tal cual se pasa (sin deduplicar ni
    // reordenar aqui: eso lo decide quien llama -- ver
    // main.cpp::selectLoco -- este metodo solo guarda). 'count'
    // no debe superar kMaxRecentLocos.
    virtual bool saveRecentLocos(const uint16_t* addresses, uint8_t count) = 0;

    // Nombre corto de un favorito (ver FavoriteLoco), pensado para verse
    // entero en una fila de tabla en el panel web sin desbordar.
    static constexpr uint8_t kMaxFavoriteNameLength = 24;

    // A diferencia de kMaxRecentLocos (acotado por caber en una pantalla
    // fisica de 240x320 sin scroll), los favoritos se gestionan desde el
    // panel web (ver EspWebPanel::handleFavoritesPage), que SI puede
    // hacer scroll: el limite aqui es solo para no crecer sin control en
    // LittleFS, no una restriccion de UI.
    static constexpr uint8_t kMaxFavoriteLocos = 12;

    // Favorito CURADO A MANO por el usuario (nombre + direccion),
    // DISTINTO de "recientes" (automatico, sin nombre, ver arriba):
    // favoritos no cambian solos, solo se anaden/renombran/borran desde
    // "/favorites" en EspWebPanel. La direccion es la clave: no puede
    // haber dos favoritos con la misma direccion (ver saveFavoriteLocos).
    struct FavoriteLoco {
        uint16_t address = 0;
        String name;
    };

    // Devuelve cuantos hay guardados (0 en el primer arranque). 'out'
    // debe tener espacio para kMaxFavoriteLocos elementos. Sin orden
    // particular garantizado (se muestran tal cual en /favorites; no son
    // un MRU como loadRecentLocos).
    virtual uint8_t loadFavoriteLocos(FavoriteLoco* out) = 0;

    // Persiste la lista COMPLETA (sustituye lo guardado). 'count' no debe
    // superar kMaxFavoriteLocos; el llamador (EspWebPanel) es quien
    // garantiza que no hay direcciones duplicadas antes de llamar aqui
    // -- este metodo no lo valida, solo persiste.
    virtual bool saveFavoriteLocos(const FavoriteLoco* list, uint8_t count) = 0;

    // ------------------------------------------------------------------
    // Senales (accesorios extendidos multiaspecto u otros de 2 aspectos)
    // ------------------------------------------------------------------
    //
    // A diferencia de Turnout (dominio, desvios: array FIJO declarado a
    // mano en main.cpp, sin gestion dinamica todavia), las senales SI son
    // gestionables en caliente desde "/signals" en EspWebPanel (anadir,
    // renombrar, borrar, editar aspectos) -- por eso viven aqui, como los
    // favoritos, con su propio load/save de lista completa.
    static constexpr uint8_t kMaxSignals = 8; // gestionadas por web, sin restriccion de pantalla fisica

    struct SignalAspect {
        String name;       // "Verde", "Rojo", "Amarillo", "Preaviso"...
        uint8_t value = 0; // DDDDDDDD tal cual lo entiende el decodificador fisico, ver
                            // ICommandStationClient::setExtAccessory() y su comentario
    };

    // Kind::Simple: 2 aspectos FIJOS (rojo/verde), mismo comando que un
    // desvio (ICommandStationClient::setTurnout) -- para senales de 2
    // luces cableadas igual que un desvio. 'aspects'/'aspectCount' se
    // ignoran para este kind.
    // Kind::Extended: hasta kMaxAspects aspectos LIBRES definidos por el
    // usuario (ver 'aspects'), cada uno con su propio valor 0-255 segun
    // RCN-213 (ICommandStationClient::setExtAccessory) -- necesario
    // porque el significado de cada valor depende del decodificador de
    // senal concreto, no hay un estandar universal (ver comentario en
    // Z21Protocol::buildSetExtAccessory).
    struct Signal {
        enum class Kind : uint8_t { Simple = 0, Extended = 1 };
        static constexpr uint8_t kMaxAspects = 6; // de sobra para senales tipicas

        uint16_t address = 0; // RawAddress (Extended) o direccion de desvio (Simple), sin offset de visualizacion
        String label;
        Kind kind = Kind::Simple;
        SignalAspect aspects[kMaxAspects];
        uint8_t aspectCount = 0;

        // Estado EN VIVO, NO se persiste (ver loadSignals()/saveSignals():
        // solo tocan address/label/kind/aspects): ultimo aspecto conocido,
        // actualizado por ICommandStationClient::ExtAccessoryInfoCallback
        // (Extended) o TurnoutInfoCallback (Simple). currentAspectKnown
        // arranca en false tras cada loadSignals(), mismo criterio que
        // "estado local conservador hasta recibir el real" que ya usa
        // main.cpp::selectLoco() para las locomotoras.
        uint8_t currentAspectValue = 0;
        bool currentAspectKnown = false;
    };

    // Devuelve cuantas hay guardadas (0 en el primer arranque). 'out'
    // debe tener espacio para kMaxSignals elementos. Los campos
    // currentAspectValue/currentAspectKnown de cada Signal devuelto
    // quedan en su valor por defecto (0/false): son estado en vivo, no
    // datos persistidos, ver comentario en Signal arriba.
    virtual uint8_t loadSignals(Signal* out) = 0;

    // Persiste SOLO address/label/kind/aspects de la lista completa
    // (ignora currentAspectValue/currentAspectKnown de cada elemento).
    // 'count' no debe superar kMaxSignals.
    virtual bool saveSignals(const Signal* list, uint8_t count) = 0;
};
