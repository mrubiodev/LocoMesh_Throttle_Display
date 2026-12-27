# Protocolo LAN Z21

Referencia: *Z21 LAN Protocol Specification* (Roco/Fleischmann, documento
público distribuido junto a la central Z21 y disponible en su web oficial).
Este documento resume solo lo que el proyecto implementa hoy en
`src/infrastructure/network/Z21Protocol.h`.

## Formato general de paquete

Todos los paquetes UDP del protocolo Z21 comparten esta cabecera:

| Offset | Tamaño | Campo    | Descripción                              |
|--------|--------|----------|-------------------------------------------|
| 0-1    | 2      | DataLen  | Longitud total del paquete (little-endian), incluye estos 2 bytes |
| 2-3    | 2      | Header   | Identifica el tipo de comando (little-endian) |
| 4..N   | N      | Payload  | Depende del Header                        |

## Comandos "X-Bus encapsulado" (Header = 0x0040)

La mayoría de comandos relacionados con locomotoras, desvíos y estado de
vía viajan encapsulados dentro de Header `0x0040`, con este payload:

| Campo         | Descripción                                    |
|---------------|--------------------------------------------------|
| XHeader       | Identifica el subcomando X-Bus                   |
| DB0..DBn      | Datos específicos del subcomando                  |
| Checksum      | XOR de XHeader + DB0..DBn                         |

Implementado en `Z21Protocol::wrapXBus()`.

## Comandos implementados

| Comando                        | Header | X-Header | Uso en el proyecto                          |
|---------------------------------|--------|----------|----------------------------------------------|
| LAN_X_GET_SERIAL_NUMBER          | 0x0010 | -        | Diagnóstico (no usado activamente aún)         |
| LAN_LOGOFF                       | 0x0030 | -        | Cierre limpio de sesión (pendiente de invocar) |
| LAN_SET_BROADCASTFLAGS            | 0x0050 | -        | Suscripción a eventos de la central (keep-alive) |
| LAN_X_SET_TRACK_POWER_ON/OFF       | 0x0040 | 0x21     | `setTrackPower()`                              |
| LAN_X_SET_STOP                    | 0x0040 | 0x80     | `emergencyStopAll()`                            |
| LAN_X_SET_LOCO_DRIVE               | 0x0040 | 0xE4     | `setLocoSpeed()` (modo 128 pasos, DB0=0x13)     |
| LAN_X_SET_LOCO_FUNCTION            | 0x0040 | 0xE4     | `setLocoFunction()` (DB0=0xF8)                  |
| LAN_X_GET_LOCO_INFO                | 0x0040 | 0xE3     | `requestLocoInfo()` (DB0=0xF0) — pide y suscribe estado |
| LAN_X_LOCO_INFO (entrante)         | 0x0040 | 0xEF     | `Z21Protocol::tryParseLocoInfo()` — parseado en `Z21Client::poll()` |
| LAN_X_SET_TURNOUT                 | 0x0040 | 0x53     | `setTurnout()` (secuencia Activate + Deactivate) |
| LAN_X_TURNOUT_INFO (entrante)       | 0x0040 | 0x43     | `Z21Protocol::tryParseTurnoutInfo()` |
| LAN_X_BC_TRACK_POWER_OFF/ON (entrante) | 0x0040 | 0x61  | `Z21Protocol::tryParseTrackPower()` |
| LAN_X_BC_STOPPED (entrante)         | 0x0040 | 0x81     | `Z21Protocol::tryParseStopped()` |
| LAN_X_SET_EXT_ACCESSORY            | 0x0040 | 0x54     | `setExtAccessory()` — señales multiaspecto u otros accesorios extendidos (RCN-213) |
| LAN_X_GET_EXT_ACCESSORY_INFO        | 0x0040 | 0x44     | `requestExtAccessoryInfo()` |
| LAN_X_EXT_ACCESSORY_INFO (entrante)  | 0x0040 | 0x44     | `Z21Protocol::tryParseExtAccessoryInfo()` — mismo X-Header que la petición, se distinguen por `DataLen` |

## Detalle: LAN_X_SET_EXT_ACCESSORY (señales multiaspecto)

Payload X-Bus (5 bytes + checksum):

```
[0x54][Adr_MSB][Adr_LSB][DDDDDDDD][0x00]
```

- `Adr_MSB/LSB`: **RawAddress según RCN-213**, sin ningún offset de
  visualización (a diferencia de los desvíos, donde `FAdr` sí se traduce a
  `DCC-Addr*4+puerto`). La spec oficial (v1.13, sec. 5.4) menciona que "la
  primera dirección de un accesorio extendido es RawAddress=4, mostrada
  como Dirección 1 en la UI", pero no da una fórmula general verificable
  — por eso este proyecto usa la RawAddress **tal cual**, la misma que se
  configura en el propio decodificador de señal, sin inventar una
  conversión que podría mandar el comando a la salida equivocada.
- `DDDDDDDD` (0-255): el aspecto a aplicar. Su significado depende
  totalmente del decodificador físico — no hay un estándar universal más
  allá de ejemplos orientativos en la spec (0=Stop, 16=Vía libre, etc.
  para el Z21 signal DECODER concreto). Por eso `ISettingsStore::Signal`
  guarda una lista de aspectos con nombre definida por el usuario
  (`/signals` en `EspWebPanel`), no una enumeración fija.
- `0x00` final: reservado, "debe quedarse a 0 hasta nuevo aviso" según la
  spec — no confundir con un campo utilizable.

`LAN_X_GET_EXT_ACCESSORY_INFO`/`LAN_X_EXT_ACCESSORY_INFO` siguen el mismo
patrón que `LAN_X_(GET_)TURNOUT_INFO`: la petición (9 bytes) y la
respuesta/broadcast (10 bytes, con el aspecto actual + `Status`:
`0x00`=válido, `0xFF`=desconocido) comparten el mismo X-Header (`0x44`),
distinguibles solo por `DataLen`.

## Detalle: LAN_X_SET_LOCO_DRIVE

Payload X-Bus (5 bytes + checksum):

```
[0xE4] [0x13] [AddrHi] [AddrLo] [DB3]
```

- `AddrHi/AddrLo`: dirección de loco codificada NMRA. Direcciones 1-127 van
  con `AddrHi=0x00`. Direcciones ≥128 usan el bit de marca `0xC0` en los
  bits altos de `AddrHi` (formato "long address").
- `DB3`: bit 7 = dirección de marcha (`1`=adelante, `0`=atrás), bits 0-6 =
  paso de velocidad (0-126 en modo 128 pasos).

## Detalle: LAN_X_SET_LOCO_FUNCTION

Payload X-Bus (4 bytes + checksum):

```
[0xE4] [0xF8] [AddrHi] [AddrLo] [DB3]
```

- `DB3` bits 0-5: índice de función (0-28 → F0-F28).
- `DB3` bits 6-7: tipo de acción. Este proyecto solo usa `00` (apagar) y
  `01` (encender); el valor `10` (alternar) existe en el protocolo pero no
  se usa porque el estado se gestiona localmente en `Locomotive`.

## Detalle: LAN_X_SET_TURNOUT

Payload X-Bus (3 bytes + checksum):

```
[0x53] [FAdr_MSB] [FAdr_LSB] [DB2]
```

- `FAdr` es la "dirección de función" del accesorio tal como la define la
  especificación Z21 (16 bits, MSB primero). **No es directamente la
  dirección del decoder DCC**: `Dcc_Addr = FAdr >> 2`, `Port = FAdr & 0x03`.
  Distintos fabricantes visualizan la numeración de forma distinta (ESU,
  Roco, Zimo...); este proyecto usa `FAdr` tal cual la introduce el
  usuario, sin reescalar. Si tu central numera las agujas de otra forma,
  ajusta `Turnout::address()` en consecuencia (ver spec sección 5).
- `DB2 = 1 0 Q 0 A 0 0 P` (bit7 **siempre a 1**, es parte fija del
  comando — un bug de una versión anterior de este código omitía ese bit):
  - `Q=0`: ejecución inmediata (modo clásico, el que usa este proyecto).
  - `A`: `1`=activar la salida, `0`=desactivar.
  - `P`: `0`=salida 1 del desvío, `1`=salida 2.
- **Secuencia Activate/Deactivate:** con `Q=0` la especificación exige
  enviar primero `Activate` y, tras una breve pausa (recomendado
  100-150 ms), `Deactivate` — igual que soltar el botón físico de un
  multiMaus. `Z21Client::setTurnout()` ya implementa esto de forma no
  bloqueante: guarda el desvío pendiente y envía el `Deactivate` en un
  `poll()` posterior, sin usar `delay()`.

## Detalle: LAN_X_GET_LOCO_INFO / LAN_X_LOCO_INFO

`LAN_X_GET_LOCO_INFO` (X-Header `0xE3`, DB0 `0xF0`) pide el estado actual
de una loco y, si el broadcast flag `0x00000001` está activo (lo está,
ver `LAN_SET_BROADCASTFLAGS` al conectar), además "suscribe" al cliente
para recibir automáticamente `LAN_X_LOCO_INFO` cada vez que esa loco
cambie por cualquier otro medio (otro throttle, un multiMaus físico...).

La respuesta `LAN_X_LOCO_INFO` (X-Header `0xEF`) trae velocidad,
dirección y funciones F0-F28 en un formato de bits bastante particular
(ver comentarios en `Z21Protocol::tryParseLocoInfo()`): por ejemplo F0-F4
van empaquetadas en un solo byte con un orden de bits que no es
correlativo (`0DSLFGHJ`), a diferencia de F5-F28 que sí van en bloques de
8 bits correlativos. `Z21Client` invoca el callback registrado con
`setLocoInfoCallback()` cada vez que llega un paquete de este tipo.

**Limitación conocida:** el parser asume que la loco está en modo 128
pasos de velocidad (el único que este proyecto envía). Si la central
tiene esa loco configurada en modo 14 o 28 pasos (campo `KKK` del
paquete), el valor de velocidad reportado no se reinterpreta a la escala
128 — ver `docs/04-plan-de-desarrollo.md` para si merece la pena
soportarlo.

## Pendiente de implementar

- **`LAN_SYSTEMSTATE_DATACHANGED`:** estado global de la central (voltaje,
  corriente, cortocircuito...). Útil para un indicador de estado en la UI.
- **`LAN_X_TURNOUT_INFO`:** confirmación del estado real de un desvío tras
  `LAN_X_SET_TURNOUT`, por si el decoder no responde como se esperaba.
- **`LAN_LOGOFF`:** cerrar sesión limpiamente al apagar/reiniciar.
