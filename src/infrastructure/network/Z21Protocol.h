#pragma once

#include <Arduino.h>
#include "../../domain/Direction.h"
#include "../../core/ICommandStationClient.h" // LocoInfo
#include "../../shared/z21_lan_protocol.h"     // constantes compartidas con Z21-Mega-GateWay (servidor)

// ============================================================================
// Z21Protocol
//
// Responsabilidad UNICA: construir e interpretar los paquetes binarios del
// protocolo LAN Z21 (Z21 LAN Protocol Specification, Modelleisenbahn GmbH,
// documento version 1.13, 06.11.2023). No sabe nada de UDP ni de WiFi (SRP).
// Z21Client usa esta clase para generar/parsear bytes y se los pasa a
// IUdpTransport.
//
// Formato general de un paquete Z21 (todo little-endian salvo que se diga
// lo contrario):
//   [0-1]  DataLen (uint16 LE, incluye estos 2 bytes)
//   [2-3]  Header  (uint16 LE)
//   [4..]  Payload (depende del header)
//
// Los comandos "X-Bus encapsulado" usan Header = 0x0040 y dentro del
// payload van: [XHeader][DB0..DBn][XOR-checksum].
// ============================================================================
class Z21Protocol {
public:
    static constexpr size_t kMaxPacketSize = 32;

    // --- LAN_X_GET_SERIAL_NUMBER (Header LAN_GET_SERIAL_NUMBER) ---
    static size_t buildGetSerialNumber(uint8_t* out) {
        size_t len = 4;
        writeU16LE(out, 0, static_cast<uint16_t>(len));
        writeU16LE(out, 2, LAN_GET_SERIAL_NUMBER);
        return len;
    }

    // --- LAN_LOGOFF (Header LAN_LOGOFF) ---
    static size_t buildLogoff(uint8_t* out) {
        size_t len = 4;
        writeU16LE(out, 0, static_cast<uint16_t>(len));
        writeU16LE(out, 2, LAN_LOGOFF);
        return len;
    }

    // --- LAN_SET_BROADCASTFLAGS (Header LAN_SET_BROADCASTFLAGS) ---
    // flags = 0x00000001 (broadcast basico: cambios de loco, sistema, etc.)
    static size_t buildSetBroadcastFlags(uint8_t* out, uint32_t flags) {
        size_t len = 8;
        writeU16LE(out, 0, static_cast<uint16_t>(len));
        writeU16LE(out, 2, LAN_SET_BROADCASTFLAGS);
        writeU32LE(out, 4, flags);
        return len;
    }

    // --- LAN_X_SET_TRACK_POWER_ON / OFF (X-Header X_HEADER_SET_TRACK_POWER, DB0 0x80/0x81) ---
    static size_t buildSetTrackPower(uint8_t* out, bool on) {
        uint8_t db0 = on ? 0x81 : 0x80;
        uint8_t xPayload[2] = {X_HEADER_SET_TRACK_POWER, db0};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_SET_STOP (parada de emergencia global, X-Header X_HEADER_SET_STOP) ---
    static size_t buildEmergencyStopAll(uint8_t* out) {
        uint8_t xPayload[1] = {X_HEADER_SET_STOP};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_GET_LOCO_INFO (X-Header X_HEADER_GET_LOCO_INFO, DB0 0xF0) ---
    // Pide el estado de una loco y de paso "suscribe" el cliente a sus
    // cambios futuros (spec sec. 4.1).
    static size_t buildGetLocoInfo(uint8_t* out, uint16_t locoAddress) {
        uint8_t addrHi, addrLo;
        encodeLocoAddress(locoAddress, addrHi, addrLo);
        uint8_t xPayload[4] = {X_HEADER_GET_LOCO_INFO, 0xF0, addrHi, addrLo};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_SET_LOCO_DRIVE (X-Header X_HEADER_SET_LOCO_DRIVE, DB0 0x13 = 128 pasos) ---
    // speedStep: 0-126 (0 = parada). direction: Forward/Reverse.
    static size_t buildSetLocoDrive(uint8_t* out, uint16_t locoAddress,
                                     uint8_t speedStep, Direction direction) {
        uint8_t addrHi, addrLo;
        encodeLocoAddress(locoAddress, addrHi, addrLo);

        // DB3: bit7 = direccion (1=adelante), bits0-6 = velocidad (0-126)
        // DCC 128: code 0 = normal stop, 1 reserved for emergency stop.
        uint8_t db3 = speedStep == 0 ? 0 : (speedStep > 126 ? 127 : speedStep + 1);
        if (direction == Direction::Forward) {
            db3 |= 0x80;
        }

        uint8_t xPayload[5] = {X_HEADER_SET_LOCO_DRIVE, 0x13, addrHi, addrLo, db3};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    static size_t buildEmergencyStopLoco(uint8_t* out, uint16_t locoAddress, Direction direction) {
        uint8_t addrHi, addrLo;
        encodeLocoAddress(locoAddress, addrHi, addrLo);
        uint8_t db3 = direction == Direction::Forward ? 0x81 : 0x01;
        uint8_t xPayload[5] = {X_HEADER_SET_LOCO_DRIVE, 0x13, addrHi, addrLo, db3};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_SET_LOCO_FUNCTION (X-Header X_HEADER_SET_LOCO_FUNCTION, DB0 0xF8) ---
    // functionIndex: 0-28 (F0-F28). on: true=encender, false=apagar.
    static size_t buildSetLocoFunction(uint8_t* out, uint16_t locoAddress,
                                        uint8_t functionIndex, bool on) {
        uint8_t addrHi, addrLo;
        encodeLocoAddress(locoAddress, addrHi, addrLo);

        // DB3 = TTNNNNNN: TT = tipo (00=off,01=on,10=alternar), NNNNNN = indice
        uint8_t tt = on ? 0x01 : 0x00;
        uint8_t db3 = (tt << 6) | (functionIndex & 0x3F);

        uint8_t xPayload[5] = {X_HEADER_SET_LOCO_FUNCTION, 0xF8, addrHi, addrLo, db3};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_SET_TURNOUT (X-Header X_HEADER_SET_TURNOUT) ---
    // DB2 = 1 0 Q 0 A 0 0 P  (bit7 fijo a 1; ver spec sec. 5.2)
    //   Q=0 -> ejecutar inmediatamente (comportamiento clasico)
    //   A=1 -> activar la salida, A=0 -> desactivar
    //   P   -> selecciona salida 1 (0) o salida 2 (1) del desvio
    static size_t buildSetTurnout(uint8_t* out, uint16_t turnoutAddress,
                                   bool diverging, bool activate) {
        uint8_t addrHi = (turnoutAddress >> 8) & 0xFF;
        uint8_t addrLo = turnoutAddress & 0xFF;

        uint8_t db2 = 0x80; // bit7 fijo
        if (activate) db2 |= 0x08; // bit3 = A
        if (diverging) db2 |= 0x01; // bit0 = P

        uint8_t xPayload[4] = {X_HEADER_SET_TURNOUT, addrHi, addrLo, db2};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_SET_EXT_ACCESSORY (X-Header X_HEADER_SET_EXT_ACCESSORY), spec sec. 5.4 ---
    // Envia un aspecto (0-255) a un accesorio extendido (tipicamente una
    // senal multiaspecto). DB3 fijo a 0x00 (reservado, ver spec: "should
    // remain initialized with 0 until further notice"). rawAddress SIN
    // ningun offset de visualizacion (ver comentario junto a
    // X_HEADER_SET_EXT_ACCESSORY en shared/z21_lan_protocol.h).
    static size_t buildSetExtAccessory(uint8_t* out, uint16_t rawAddress,
                                        uint8_t aspectValue) {
        uint8_t addrHi = (rawAddress >> 8) & 0xFF;
        uint8_t addrLo = rawAddress & 0xFF;
        uint8_t xPayload[5] = {X_HEADER_SET_EXT_ACCESSORY, addrHi, addrLo,
                                aspectValue, 0x00};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- LAN_X_GET_EXT_ACCESSORY_INFO (X-Header X_HEADER_GET_EXT_ACCESSORY_INFO), spec sec. 5.5 ---
    // Sondea el ultimo aspecto conocido de un accesorio extendido. DB2
    // fijo a 0x00 (reservado). La respuesta llega como
    // LAN_X_EXT_ACCESSORY_INFO, ver tryParseExtAccessoryInfo() mas abajo.
    static size_t buildGetExtAccessoryInfo(uint8_t* out, uint16_t rawAddress) {
        uint8_t addrHi = (rawAddress >> 8) & 0xFF;
        uint8_t addrLo = rawAddress & 0xFF;
        uint8_t xPayload[4] = {X_HEADER_GET_EXT_ACCESSORY_INFO, addrHi, addrLo, 0x00};
        return wrapXBus(out, xPayload, sizeof(xPayload));
    }

    // --- Parseo de LAN_X_LOCO_INFO (X-Header X_HEADER_LOCO_INFO), spec sec. 4.4 ---
    // Devuelve true si 'data' contiene un LAN_X_LOCO_INFO valido y rellena
    // 'outInfo'. Ignora (devuelve false) cualquier otro paquete.
    static bool tryParseLocoInfo(const uint8_t* data, size_t length,
                                  LocoInfo& outInfo) {
        // Cabecera minima: DataLen(2) + Header(2) + XHeader(1) + Adr(2) +
        // KKK(1) + Speed(1) = 9 bytes como minimo antes del checksum.
        if (length < 10 || !validXFrame(data, length)) return false;
        uint16_t header = readU16LE(data, 2);
        if (header != LAN_X) return false;
        if (data[4] != X_HEADER_LOCO_INFO) return false;

        outInfo.address = static_cast<uint16_t>((data[5] & 0x3F) << 8) | data[6];

        uint8_t db2 = data[7]; // 0000BKKK
        outInfo.busyByOtherController = (db2 & 0x08) != 0;
        // The UI's scale is 0..126; the station's reported code depends on KKK.

        uint8_t db3 = data[8]; // RVVVVVVV
        outInfo.direction = (db3 & 0x80) ? Direction::Forward : Direction::Reverse;
        const uint8_t code = db3 & 0x7F;
        switch (db2 & 0x07) {
            case 4: outInfo.speedStep = code <= 1 ? 0 : code - 1; break;
            case 0: { // 14 steps, projected onto the UI's 126-step scale
                const uint8_t low = code & 0x0F;
                outInfo.speedStep = low <= 1 ? 0 : (low - 1) * 9;
                break;
            }
            case 2: { // 28 steps: V5 supplies the intermediate speed bit
                const uint8_t low = code & 0x0F;
                const uint8_t step = low <= 1 ? 0 : (low - 2) * 2 + ((code & 0x10) ? 2 : 1);
                outInfo.speedStep = (static_cast<uint16_t>(step) * 126 + 14) / 28;
                break;
            }
            default: return false;
        }

        for (uint8_t i = 0; i < LocoInfo::kFunctionCount; ++i) {
            outInfo.functions[i] = false;
        }

        // DB4 = 0DSLFGHJ -> F0(L) en bit4, F1(J) bit0, F2(H) bit1, F3(G) bit2, F4(F) bit3
        if (length >= 11) {
            uint8_t db4 = data[9];
            outInfo.functions[0] = (db4 & 0x10) != 0; // F0
            outInfo.functions[1] = (db4 & 0x01) != 0; // F1
            outInfo.functions[2] = (db4 & 0x02) != 0; // F2
            outInfo.functions[3] = (db4 & 0x04) != 0; // F3
            outInfo.functions[4] = (db4 & 0x08) != 0; // F4
        }
        // DB5 = F5-F12, bit0 = F5
        if (length >= 12) {
            uint8_t db5 = data[10];
            for (uint8_t bit = 0; bit < 8; ++bit) {
                outInfo.functions[5 + bit] = (db5 & (1 << bit)) != 0;
            }
        }
        // DB6 = F13-F20, bit0 = F13
        if (length >= 13) {
            uint8_t db6 = data[11];
            for (uint8_t bit = 0; bit < 8; ++bit) {
                outInfo.functions[13 + bit] = (db6 & (1 << bit)) != 0;
            }
        }
        // DB7 = F21-F28, bit0 = F21
        if (length >= 14) {
            uint8_t db7 = data[12];
            for (uint8_t bit = 0; bit < 8; ++bit) {
                outInfo.functions[21 + bit] = (db7 & (1 << bit)) != 0;
            }
        }
        // F29-F31 (DB8) se ignoran: LocoInfo solo modela F0-F28 (ver
        // domain/Locomotive::kFunctionCount).

        return true;
    }

    // --- Parseo de LAN_X_TURNOUT_INFO (X-Header X_HEADER_TURNOUT_INFO), spec sec. 5.3 ---
    // Devuelve true si 'data' contiene un LAN_X_TURNOUT_INFO valido y rellena
    // 'outInfo'. Llega como respuesta directa a un SET_TURNOUT propio, o como
    // broadcast espontaneo si otro cliente movio el mismo desvio (para eso
    // este cliente esta suscrito con BCFLAG_BASIC desde Z21Client::begin()).
    static bool tryParseTurnoutInfo(const uint8_t* data, size_t length,
                                     TurnoutInfo& outInfo) {
        // DataLen(2) + Header(2) + XHeader(1) + AdrMSB(1) + AdrLSB(1) +
        // DB2(1) + checksum(1) = 9 bytes exactos (a diferencia de LOCO_INFO,
        // aqui no hay bytes opcionales de funciones).
        if (length != 9 || !validXFrame(data, length)) return false;
        uint16_t header = readU16LE(data, 2);
        if (header != LAN_X) return false;
        if (data[4] != X_HEADER_TURNOUT_INFO) return false;

        // Direccion de accesorio: 16 bits COMPLETOS, sin el enmascarado
        // "& 0x3F" que si lleva la direccion de loco (ver LAN_X_LOCO_INFO
        // mas arriba) -- misma distincion que ya hace el servidor.
        outInfo.address = static_cast<uint16_t>(data[5]) << 8 | data[6];

        uint8_t zz = data[7] & 0x03; // DB2 = 000000ZZ
        switch (zz) {
            case 0x01: // Output1 (P=0, recto)
                outInfo.state = TurnoutState::Straight;
                outInfo.known = true;
                break;
            case 0x02: // Output2 (P=1, desviado)
                outInfo.state = TurnoutState::Diverging;
                outInfo.known = true;
                break;
            default: // 0x00 NotSwitched, 0x03 Invalid: sin posicion fiable
                outInfo.known = false;
                break;
        }
        return true;
    }

    // --- Parseo de LAN_X_BC_TRACK_POWER_OFF/ON (X-Header X_HEADER_BC_TRACK_POWER), spec sec. 2.5/2.6 ---
    // Devuelve true si 'data' es uno de estos dos broadcasts y rellena 'outOn'.
    // Sin direccion: afecta a TODA la via.
    static bool tryParseTrackPower(const uint8_t* data, size_t length, bool& outOn) {
        // DataLen(2) + Header(2) + XHeader(1) + DB0(1) + checksum(1) = 7 bytes.
        if (length != 7 || !validXFrame(data, length)) return false;
        uint16_t header = readU16LE(data, 2);
        if (header != LAN_X) return false;
        if (data[4] != X_HEADER_BC_TRACK_POWER) return false;

        if (data[5] > 1) return false;
        outOn = (data[5] == 0x01); // DB0: 0x00=OFF, 0x01=ON
        return true;
    }

    // --- Parseo de LAN_X_EXT_ACCESSORY_INFO (X-Header X_HEADER_EXT_ACCESSORY_INFO), spec sec. 5.6 ---
    // Llega como respuesta a buildGetExtAccessoryInfo() propio, o como
    // broadcast espontaneo si otro cliente/handset cambio el aspecto del
    // mismo accesorio (para eso este cliente esta suscrito con
    // BCFLAG_BASIC, igual que TURNOUT_INFO). Devuelve true y rellena
    // 'outInfo' si 'data' es un LAN_X_EXT_ACCESSORY_INFO valido.
    static bool tryParseExtAccessoryInfo(const uint8_t* data, size_t length,
                                          ExtAccessoryInfo& outInfo) {
        // DataLen(2) + Header(2) + XHeader(1) + AdrMSB(1) + AdrLSB(1) +
        // DDDDDDDD(1) + Status(1) + checksum(1) = 10 bytes exactos. Esto
        // distingue la respuesta/broadcast (lo unico que este cliente
        // puede RECIBIR) de la peticion GET de 9 bytes que el mismo
        // XHeader 0x44 representa saliente (ver comentario en
        // shared/z21_lan_protocol.h) -- un cliente nunca se recibe a si
        // mismo su propia peticion GET, asi que 10 bytes es suficiente
        // para saber que esto es una respuesta.
        if (length != 10 || !validXFrame(data, length)) return false;
        uint16_t header = readU16LE(data, 2);
        if (header != LAN_X) return false;
        if (data[4] != X_HEADER_EXT_ACCESSORY_INFO) return false;

        outInfo.rawAddress = static_cast<uint16_t>(data[5]) << 8 | data[6];
        outInfo.aspectValue = data[7];
        outInfo.valid = (data[8] == 0x00); // Status: 0x00=Data Valid, 0xFF=Data Unknown
        return true;
    }

    // --- Parseo de LAN_X_BC_STOPPED (X-Header X_HEADER_BC_STOPPED), spec sec. 2.13 ---
    // Devuelve true si 'data' es este broadcast. A diferencia de
    // X_HEADER_SET_STOP saliente (payload de 1 byte), este SI lleva DB0
    // (fijo a 0x00 -- ver comentario junto a la macro en
    // shared/z21_lan_protocol.h), sin mas datos utiles.
    static bool tryParseStopped(const uint8_t* data, size_t length) {
        // DataLen(2) + Header(2) + XHeader(1) + DB0(1) + checksum(1) = 7 bytes.
        if (length != 7 || !validXFrame(data, length)) return false;
        uint16_t header = readU16LE(data, 2);
        if (header != LAN_X) return false;
        return data[4] == X_HEADER_BC_STOPPED && data[5] == 0;
    }

private:
    static bool validXFrame(const uint8_t* data, size_t length) {
        if (!data || length < 6 || readU16LE(data, 0) != length) return false;
        uint8_t checksum = 0;
        for (size_t i = 4; i < length; ++i) checksum ^= data[i];
        return checksum == 0;
    }

    static void writeU16LE(uint8_t* buf, size_t offset, uint16_t value) {
        buf[offset] = value & 0xFF;
        buf[offset + 1] = (value >> 8) & 0xFF;
    }

    static void writeU32LE(uint8_t* buf, size_t offset, uint32_t value) {
        buf[offset] = value & 0xFF;
        buf[offset + 1] = (value >> 8) & 0xFF;
        buf[offset + 2] = (value >> 16) & 0xFF;
        buf[offset + 3] = (value >> 24) & 0xFF;
    }

    static uint16_t readU16LE(const uint8_t* buf, size_t offset) {
        return static_cast<uint16_t>(buf[offset]) |
               (static_cast<uint16_t>(buf[offset + 1]) << 8);
    }

    // Codificacion de direccion de loco segun NMRA/Z21:
    // direcciones 1-127 -> addrHi=0x00; direcciones >=128 -> bits altos con
    // marca 0xC0 en el byte alto (formato "long address").
    static void encodeLocoAddress(uint16_t address, uint8_t& hi, uint8_t& lo) {
        if (address <= 127) {
            hi = 0x00;
            lo = address & 0xFF;
        } else {
            hi = 0xC0 | ((address >> 8) & 0x3F);
            lo = address & 0xFF;
        }
    }

    // Envuelve un payload X-Bus dentro de un paquete Z21 completo:
    // DataLen + Header(LAN_X) + payload + checksum XOR de todo el payload.
    static size_t wrapXBus(uint8_t* out, const uint8_t* xPayload, size_t xLen) {
        size_t len = 4 + xLen + 1; // header Z21(4) + payload + checksum(1)
        writeU16LE(out, 0, static_cast<uint16_t>(len));
        writeU16LE(out, 2, LAN_X);

        uint8_t checksum = 0;
        for (size_t i = 0; i < xLen; ++i) {
            out[4 + i] = xPayload[i];
            checksum ^= xPayload[i];
        }
        out[4 + xLen] = checksum;
        return len;
    }
};
