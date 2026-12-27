#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include "../../core/ISettingsStore.h"
#include "../../config/PinConfig.h" // SERIAL_DEBUG, ver begin()

// ============================================================================
// LittleFsSettingsStore
//
// Unica clase del proyecto que toca LittleFS directamente. Persiste dos
// ficheros pequenos en la flash del ESP8266:
//
//   /touch.cal  - 3 bytes bool (swapAxes, invertX, invertY) + 4x int16_t
//                 (rawXMin, rawXMax, rawYMin, rawYMax), binario.
//   /wifi.cfg   - 1 byte con el numero de redes guardadas (0-3), seguido
//                 de esa cantidad de pares (ssid, password) con prefijo
//                 de longitud (uint8_t cada uno), binario.
//   /z21host.cfg - IP (o hostname) de la central Z21 con prefijo de
//                 longitud (uint8_t), binario. Ausente = usar
//                 Z21_HOST_IP de NetworkConfig.h (primer arranque).
//   /z21port.cfg - puerto UDP de la central Z21 (uint16_t), binario.
//                 Ausente = usar Z21_UDP_PORT de NetworkConfig.h.
//   /apportal.cfg - SSID+password del Access Point de configuracion
//                 propio, mismo formato que /webauth.cfg. Ausente = usar
//                 AP_PORTAL_SSID/PASSWORD de NetworkConfig.h.
//   /webauth.cfg - usuario+password del panel web, cada uno con prefijo
//                 de longitud (uint8_t), binario. Ausente = panel sin
//                 autenticacion (ver ISettingsStore::loadWebAuth).
//   /recentlocos.cfg - 1 byte de cantidad + esa cantidad de uint16_t
//                 (direccion DCC), binario, mas reciente primero. Sin
//                 nombres (ver ISettingsStore::kMaxRecentLocos).
//   /favlocos.cfg - 1 byte de cantidad + esa cantidad de
//                 (uint16_t direccion + nombre con prefijo de longitud),
//                 binario. Curados a mano desde /favorites en
//                 EspWebPanel (ver ISettingsStore::FavoriteLoco).
//   /signals.cfg  - 1 byte de cantidad + por senal: direccion(uint16_t) +
//                 label + kind(1 byte) + aspectCount(1 byte) + aspectos
//                 (nombre + valor 1 byte cada uno), binario. Gestionadas
//                 desde /signals en EspWebPanel (ver ISettingsStore::Signal).
//
// Se usa binario simple en vez de JSON porque el proyecto no depende de
// ninguna libreria de parseo (ver platformio.ini) y el volumen de datos es
// minimo; anadir ArduinoJson solo para esto seria una dependencia
// injustificada (YAGNI).
// ============================================================================
class LittleFsSettingsStore : public ISettingsStore {
public:
    bool begin() override {
        if (LittleFS.begin()) {
            return true;
        }
        // Primer arranque tipico: la particion LittleFS no esta formateada
        // todavia. Se formatea una vez y se reintenta montar.
#ifdef SERIAL_DEBUG
        Serial.println("LittleFS sin formatear, formateando...");
#endif
        if (!LittleFS.format()) {
            return false;
        }
        return LittleFS.begin();
    }

    bool loadTouchCalibration(TouchCalibration& out) override {
        File f = LittleFS.open(kTouchCalPath, "r");
        if (!f) {
            return false; // no habia calibracion guardada (primer arranque)
        }
        bool ok = f.size() == kTouchCalFileSize &&
                  readBool(f, out.swapAxes) && readBool(f, out.invertX) &&
                  readBool(f, out.invertY) && readInt16(f, out.rawXMin) &&
                  readInt16(f, out.rawXMax) && readInt16(f, out.rawYMin) &&
                  readInt16(f, out.rawYMax);
        f.close();
        return ok;
    }

    bool saveTouchCalibration(const TouchCalibration& calibration) override {
        File f = LittleFS.open(kTouchCalPath, "w");
        if (!f) {
            return false;
        }
        bool ok = writeBool(f, calibration.swapAxes) &&
                  writeBool(f, calibration.invertX) &&
                  writeBool(f, calibration.invertY) &&
                  writeInt16(f, calibration.rawXMin) &&
                  writeInt16(f, calibration.rawXMax) &&
                  writeInt16(f, calibration.rawYMin) &&
                  writeInt16(f, calibration.rawYMax);
        f.close();
        return ok;
    }

    bool clearTouchCalibration() override {
        // LittleFS.remove() en un fichero que ya no existe devuelve
        // false, pero el estado final deseado ("sin calibracion
        // guardada") ya se cumple en ese caso -- mismo criterio que
        // saveWebAuth(password vacio) al desactivar la autenticacion.
        LittleFS.remove(kTouchCalPath);
        return true;
    }

    uint8_t loadWifiNetworks(WifiCredential* out, uint8_t maxCount) override {
        File f = LittleFS.open(kWifiCfgPath, "r");
        if (!f) {
            return 0; // no habia redes guardadas (primer arranque)
        }
        uint8_t storedCount = 0;
        if (f.read(&storedCount, 1) != 1 || storedCount > kMaxSavedWifiNetworks) {
            f.close();
            return 0; // fichero corrupto/inesperado, se trata como vacio
        }

        uint8_t loaded = 0;
        for (uint8_t i = 0; i < storedCount; ++i) {
            String ssid, password;
            bool ok = readLengthPrefixedString(f, ssid, kMaxSsidLength) &&
                      readLengthPrefixedString(f, password, kMaxPasswordLength);
            if (!ok) break; // corte inesperado del fichero: nos quedamos con lo leido hasta ahora
            if (loaded < maxCount) {
                out[loaded].ssid = ssid;
                out[loaded].password = password;
                ++loaded;
            }
        }
        f.close();
        return loaded;
    }

    bool saveWifiNetworks(const WifiCredential* networks, uint8_t count) override {
        if (count > kMaxSavedWifiNetworks) {
            return false;
        }
        File f = LittleFS.open(kWifiCfgPath, "w");
        if (!f) {
            return false;
        }
        bool ok = f.write(&count, 1) == 1;
        for (uint8_t i = 0; ok && i < count; ++i) {
            if (networks[i].ssid.length() > kMaxSsidLength ||
                networks[i].password.length() > kMaxPasswordLength) {
                ok = false; // fuera de los limites del estandar 802.11/WPA2
                break;
            }
            ok = writeLengthPrefixedString(f, networks[i].ssid) &&
                 writeLengthPrefixedString(f, networks[i].password);
        }
        f.close();
        return ok;
    }

    bool loadZ21HostIp(String& out) override {
        File f = LittleFS.open(kZ21HostPath, "r");
        if (!f) {
            return false; // no habia IP guardada (primer arranque)
        }
        bool ok = readLengthPrefixedString(f, out, kMaxHostLength);
        f.close();
        return ok && out.length() > 0;
    }

    bool saveZ21HostIp(const String& ip) override {
        if (ip.length() == 0 || ip.length() > kMaxHostLength) {
            return false;
        }
        File f = LittleFS.open(kZ21HostPath, "w");
        if (!f) {
            return false;
        }
        bool ok = writeLengthPrefixedString(f, ip);
        f.close();
        return ok;
    }

    // /z21port.cfg: 2 bytes (uint16_t), binario. Fichero SEPARADO de
    // /z21host.cfg a proposito, ver comentario en ISettingsStore.
    bool loadZ21HostPort(uint16_t& out) override {
        File f = LittleFS.open(kZ21PortPath, "r");
        if (!f) {
            return false; // no habia puerto guardado (primer arranque)
        }
        uint16_t port = 0;
        bool ok = f.read(reinterpret_cast<uint8_t*>(&port), sizeof(port)) == sizeof(port);
        f.close();
        if (ok) out = port;
        return ok && port > 0;
    }

    bool saveZ21HostPort(uint16_t port) override {
        if (port == 0) return false;
        File f = LittleFS.open(kZ21PortPath, "w");
        if (!f) {
            return false;
        }
        bool ok = f.write(reinterpret_cast<const uint8_t*>(&port), sizeof(port)) == sizeof(port);
        f.close();
        return ok;
    }

    // /apportal.cfg: mismo formato que /webauth.cfg (usuario+password con
    // prefijo de longitud) -- aqui "usuario" es en realidad el SSID, pero
    // el formato binario es identico, no hace falta inventar uno nuevo.
    bool loadApPortalCredentials(String& ssid, String& password) override {
        File f = LittleFS.open(kApPortalPath, "r");
        if (!f) {
            return false; // no habia nada guardado (primer arranque)
        }
        bool ok = readLengthPrefixedString(f, ssid, kMaxSsidLength) &&
                  readLengthPrefixedString(f, password, kMaxPasswordLength);
        f.close();
        return ok && ssid.length() > 0;
    }

    bool saveApPortalCredentials(const String& ssid, const String& password) override {
        if (ssid.length() == 0 || ssid.length() > kMaxSsidLength ||
            password.length() > kMaxPasswordLength) {
            return false;
        }
        File f = LittleFS.open(kApPortalPath, "w");
        if (!f) {
            return false;
        }
        bool ok = writeLengthPrefixedString(f, ssid) &&
                  writeLengthPrefixedString(f, password);
        f.close();
        return ok;
    }

    // /webauth.cfg: mismo formato longitud-prefijo que el resto. Ausente
    // = sin autenticacion configurada (panel abierto), ver contrato en
    // ISettingsStore. saveWebAuth con password vacio BORRA el fichero en
    // vez de guardar un password vacio -- asi loadWebAuth() vuelve a
    // devolver false y el criterio de "sin fichero = sin autenticacion"
    // no necesita un caso especial aparte para "autenticacion guardada
    // pero vacia".
    bool loadWebAuth(String& user, String& password) override {
        File f = LittleFS.open(kWebAuthPath, "r");
        if (!f) {
            return false; // no configurada (primer arranque o desactivada)
        }
        bool ok = readLengthPrefixedString(f, user, kMaxAuthFieldLength) &&
                  readLengthPrefixedString(f, password, kMaxAuthFieldLength);
        f.close();
        return ok && password.length() > 0;
    }

    bool saveWebAuth(const String& user, const String& password) override {
        if (password.length() == 0) {
            // Desactivar: si no habia fichero, LittleFS.remove() simplemente
            // devuelve false y aqui lo tratamos como exito igualmente (el
            // estado final deseado -- "sin autenticacion" -- ya se cumple).
            LittleFS.remove(kWebAuthPath);
            return true;
        }
        if (user.length() > kMaxAuthFieldLength || password.length() > kMaxAuthFieldLength) {
            return false;
        }
        File f = LittleFS.open(kWebAuthPath, "w");
        if (!f) {
            return false;
        }
        bool ok = writeLengthPrefixedString(f, user) &&
                  writeLengthPrefixedString(f, password);
        f.close();
        return ok;
    }

    // /recentlocos.cfg: 1 byte de cantidad + esa cantidad de uint16_t
    // (direccion), binario, sin nombres -- ver comentario de
    // ISettingsStore::kMaxRecentLocos sobre por que no hay texto libre
    // aqui (evita tener que reutilizar/generalizar un teclado de texto
    // solo para esto, YAGNI por ahora).
    uint8_t loadRecentLocos(uint16_t* out) override {
        File f = LittleFS.open(kRecentLocosPath, "r");
        if (!f) {
            return 0; // no habia nada guardado (primer arranque)
        }
        uint8_t storedCount = 0;
        if (f.read(&storedCount, 1) != 1 ||
            storedCount > ISettingsStore::kMaxRecentLocos) {
            f.close();
            return 0; // fichero corrupto/inesperado, se trata como vacio
        }
        uint8_t loaded = 0;
        for (uint8_t i = 0; i < storedCount; ++i) {
            uint16_t address = 0;
            if (f.read(reinterpret_cast<uint8_t*>(&address), sizeof(address)) !=
                sizeof(address)) {
                break; // corte inesperado del fichero: nos quedamos con lo leido
            }
            out[loaded++] = address;
        }
        f.close();
        return loaded;
    }

    bool saveRecentLocos(const uint16_t* addresses, uint8_t count) override {
        if (count > ISettingsStore::kMaxRecentLocos) {
            return false;
        }
        File f = LittleFS.open(kRecentLocosPath, "w");
        if (!f) {
            return false;
        }
        bool ok = f.write(&count, 1) == 1;
        for (uint8_t i = 0; ok && i < count; ++i) {
            ok = f.write(reinterpret_cast<const uint8_t*>(&addresses[i]),
                          sizeof(addresses[i])) == sizeof(addresses[i]);
        }
        f.close();
        return ok;
    }

    // /favlocos.cfg: 1 byte de cantidad + esa cantidad de
    // (uint16_t direccion + nombre con prefijo de longitud), binario.
    // Mismo formato que /wifi.cfg para el nombre (readLengthPrefixedString
    // ya soporta hasta 64 bytes, de sobra para
    // ISettingsStore::kMaxFavoriteNameLength=24).
    uint8_t loadFavoriteLocos(ISettingsStore::FavoriteLoco* out) override {
        File f = LittleFS.open(kFavLocosPath, "r");
        if (!f) {
            return 0; // no habia nada guardado (primer arranque)
        }
        uint8_t storedCount = 0;
        if (f.read(&storedCount, 1) != 1 ||
            storedCount > ISettingsStore::kMaxFavoriteLocos) {
            f.close();
            return 0; // fichero corrupto/inesperado, se trata como vacio
        }
        uint8_t loaded = 0;
        for (uint8_t i = 0; i < storedCount; ++i) {
            uint16_t address = 0;
            if (f.read(reinterpret_cast<uint8_t*>(&address), sizeof(address)) !=
                sizeof(address)) {
                break; // corte inesperado del fichero: nos quedamos con lo leido
            }
            String name;
            if (!readLengthPrefixedString(f, name, ISettingsStore::kMaxFavoriteNameLength)) {
                break;
            }
            out[loaded].address = address;
            out[loaded].name = name;
            ++loaded;
        }
        f.close();
        return loaded;
    }

    bool saveFavoriteLocos(const ISettingsStore::FavoriteLoco* list, uint8_t count) override {
        if (count > ISettingsStore::kMaxFavoriteLocos) {
            return false;
        }
        File f = LittleFS.open(kFavLocosPath, "w");
        if (!f) {
            return false;
        }
        bool ok = f.write(&count, 1) == 1;
        for (uint8_t i = 0; ok && i < count; ++i) {
            ok = f.write(reinterpret_cast<const uint8_t*>(&list[i].address),
                          sizeof(list[i].address)) == sizeof(list[i].address);
            if (ok) ok = writeLengthPrefixedString(f, list[i].name);
        }
        f.close();
        return ok;
    }

    // /signals.cfg: 1 byte de cantidad + por cada senal: uint16_t address +
    // nombre con prefijo de longitud + 1 byte kind + 1 byte aspectCount +
    // por cada aspecto: nombre con prefijo de longitud + 1 byte value.
    // SOLO address/label/kind/aspects -- currentAspectValue/
    // currentAspectKnown son estado en vivo, nunca se escriben aqui (ver
    // contrato completo en ISettingsStore::Signal/loadSignals/saveSignals).
    uint8_t loadSignals(ISettingsStore::Signal* out) override {
        File f = LittleFS.open(kSignalsPath, "r");
        if (!f) {
            return 0; // no habia nada guardado (primer arranque)
        }
        uint8_t storedCount = 0;
        if (f.read(&storedCount, 1) != 1 || storedCount > ISettingsStore::kMaxSignals) {
            f.close();
            return 0; // fichero corrupto/inesperado, se trata como vacio
        }
        uint8_t loaded = 0;
        for (uint8_t i = 0; i < storedCount; ++i) {
            ISettingsStore::Signal signal; // currentAspectValue/Known quedan en su default (0/false)

            uint16_t address = 0;
            if (f.read(reinterpret_cast<uint8_t*>(&address), sizeof(address)) !=
                sizeof(address)) {
                break;
            }
            signal.address = address;

            if (!readLengthPrefixedString(f, signal.label, kMaxSignalFieldLength)) break;

            uint8_t kindByte = 0;
            if (f.read(&kindByte, 1) != 1) break;
            signal.kind = (kindByte == 1) ? ISettingsStore::Signal::Kind::Extended
                                           : ISettingsStore::Signal::Kind::Simple;

            uint8_t aspectCount = 0;
            if (f.read(&aspectCount, 1) != 1 ||
                aspectCount > ISettingsStore::Signal::kMaxAspects) {
                break;
            }
            bool aspectsOk = true;
            for (uint8_t a = 0; a < aspectCount && aspectsOk; ++a) {
                String aspectName;
                if (!readLengthPrefixedString(f, aspectName, kMaxSignalFieldLength)) {
                    aspectsOk = false;
                    break;
                }
                uint8_t aspectValue = 0;
                if (f.read(&aspectValue, 1) != 1) {
                    aspectsOk = false;
                    break;
                }
                signal.aspects[a].name = aspectName;
                signal.aspects[a].value = aspectValue;
            }
            if (!aspectsOk) break;
            signal.aspectCount = aspectCount;

            out[loaded++] = signal;
        }
        f.close();
        return loaded;
    }

    bool saveSignals(const ISettingsStore::Signal* list, uint8_t count) override {
        if (count > ISettingsStore::kMaxSignals) {
            return false;
        }
        File f = LittleFS.open(kSignalsPath, "w");
        if (!f) {
            return false;
        }
        bool ok = f.write(&count, 1) == 1;
        for (uint8_t i = 0; ok && i < count; ++i) {
            const ISettingsStore::Signal& signal = list[i];
            ok = f.write(reinterpret_cast<const uint8_t*>(&signal.address),
                          sizeof(signal.address)) == sizeof(signal.address);
            if (ok) ok = writeLengthPrefixedString(f, signal.label);
            if (ok) {
                uint8_t kindByte = (signal.kind == ISettingsStore::Signal::Kind::Extended) ? 1 : 0;
                ok = f.write(&kindByte, 1) == 1;
            }
            if (ok) ok = f.write(&signal.aspectCount, 1) == 1;
            for (uint8_t a = 0; ok && a < signal.aspectCount; ++a) {
                ok = writeLengthPrefixedString(f, signal.aspects[a].name);
                if (ok) ok = f.write(&signal.aspects[a].value, 1) == 1;
            }
        }
        f.close();
        return ok;
    }

private:
    static constexpr const char* kTouchCalPath = "/touch.cal";
    static constexpr const char* kWifiCfgPath = "/wifi.cfg";
    static constexpr const char* kZ21HostPath = "/z21host.cfg";
    static constexpr const char* kZ21PortPath = "/z21port.cfg";
    static constexpr const char* kApPortalPath = "/apportal.cfg";
    static constexpr const char* kWebAuthPath = "/webauth.cfg";
    static constexpr const char* kRecentLocosPath = "/recentlocos.cfg";
    static constexpr const char* kFavLocosPath = "/favlocos.cfg";
    static constexpr const char* kSignalsPath = "/signals.cfg";
    static constexpr size_t kTouchCalFileSize = 3 * sizeof(uint8_t) + 4 * sizeof(int16_t);
    static constexpr uint8_t kMaxSsidLength = 32;     // limite SSID 802.11
    static constexpr uint8_t kMaxPasswordLength = 64; // limite password WPA2
    static constexpr uint8_t kMaxHostLength = 45;     // sobra para IPv4 ("255.255.255.255" = 15)
    static constexpr uint8_t kMaxAuthFieldLength = 32; // sobra para usuario/password del panel
    static constexpr uint8_t kMaxSignalFieldLength = 24; // etiqueta de senal o nombre de aspecto

    static bool writeBool(File& f, bool value) {
        uint8_t b = value ? 1 : 0;
        return f.write(&b, 1) == 1;
    }

    static bool readBool(File& f, bool& out) {
        uint8_t b = 0;
        if (f.read(&b, 1) != 1) return false;
        out = (b != 0);
        return true;
    }

    static bool writeInt16(File& f, int16_t value) {
        return f.write(reinterpret_cast<const uint8_t*>(&value), sizeof(value)) ==
               sizeof(value);
    }

    static bool readInt16(File& f, int16_t& out) {
        return f.read(reinterpret_cast<uint8_t*>(&out), sizeof(out)) == sizeof(out);
    }

    static bool writeLengthPrefixedString(File& f, const String& value) {
        uint8_t length = static_cast<uint8_t>(value.length());
        if (f.write(&length, 1) != 1) {
            return false;
        }
        if (length == 0) {
            return true;
        }
        return f.write(reinterpret_cast<const uint8_t*>(value.c_str()), length) ==
               length;
    }

    static bool readLengthPrefixedString(File& f, String& out, uint8_t maxLength) {
        uint8_t length = 0;
        if (f.read(&length, 1) != 1 || length > maxLength) {
            return false;
        }
        if (length == 0) {
            out = "";
            return true;
        }
        char buffer[kMaxSsidLength > kMaxPasswordLength ? kMaxSsidLength + 1
                                                          : kMaxPasswordLength + 1];
        if (f.read(reinterpret_cast<uint8_t*>(buffer), length) != length) {
            return false;
        }
        buffer[length] = '\0';
        out = String(buffer);
        return true;
    }
};
