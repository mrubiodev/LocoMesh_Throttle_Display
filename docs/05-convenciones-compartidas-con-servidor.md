# Convenciones compartidas con Z21-Mega-GateWay (servidor)

Este documento nace de comparar este repo (throttle, **cliente** Z21) con
[Z21-Mega-GateWay](https://github.com/mrubiodev/Z21-Mega-GateWay) (**servidor**/
emulador Z21 al que este throttle se conecta), para que trabajar en uno y
otro no se sienta como cambiar de idioma. No es un documento teórico: cada
punto está verificado leyendo código real de ambos repos en la fecha de
creación de este archivo. Candidato a copiarse (y mantenerse) también en
`Z21-Mega-GateWay/docs/`, mismo criterio de sincronización manual que
`src/shared/z21_lan_protocol.h`.

## Ya coincide (validado, no tocar)

| Aspecto | Cliente (este repo) | Servidor |
|---|---|---|
| `AGENT.md` como bitácora de decisiones para agentes IA, con "no reabrir sin motivo" | Sí | Sí |
| Interfaces abstractas con prefijo `I` + inyección de dependencias (DIP) | `IWifiManager`, `ICommandStationClient`, `ITouchInput`... | `ITractionBackend` |
| Contrato explícito "nunca bloquea" documentado en el propio header de la interfaz | `IWifiManager::beginConnect()` | `ITractionBackend::poll()` |
| WiFi: hasta 3 redes guardadas + fallback a Access Point | `WifiConnectionManager`, `kMaxSavedWifiNetworks = 3` | `esp8266_wifi.ino`, `WIFI_MAX_NETWORKS 3` |
| Timeout de conexión STA por red | 10000 ms (`kAttemptTimeoutMs`) | 10000 ms (`STA_CONNECT_TIMEOUT_MS`) |
| Persistencia binaria simple (sin JSON) para configuración en flash | LittleFS (`LittleFsSettingsStore`) | EEPROM (`loadConfig`/`saveConfig`) |
| Fachada única por módulo (un header, el resto es detalle interno) | `ui/StatusBar.h` (solo main.cpp lo usa) | `display_manager.h` (solo `mega_z21.ino` lo incluye) |

## Donde SÍ hay diferencias mecánicas de estilo

No son errores — cada repo es internamente consistente — pero si vais a
saltar de uno a otro a menudo, conviene tenerlas identificadas:

| | Cliente (este repo) | Servidor |
|---|---|---|
| Indentación | 4 espacios | 2 espacios |
| Puntero/referencia | pegado al tipo: `const String& ssid` | pegado al nombre: `const String &s` |
| Cabecera de fichero | banner `// ====...` + prosa | bloque `/* ... */` con nombre de archivo y separador `----` |
| Historial de cambios | centralizado en `AGENT.md` (checklist) | por archivo, al final de cada header relevante ("Historial de cambios") |
| Constantes de protocolo/config | `#define` en `config/*.h` y `shared/`; `static constexpr kPascalCase` dentro de clases para el resto | `#define UPPER_SNAKE` en casi todo (estilo .ino/embebido clásico) |
| Getters | sin prefijo: `hostIp()`, `isConnected()` | con prefijo: `getLocoState()`, `getTrackState()` |

### Regla práctica

- **Dentro de cada repo**: seguir el estilo ya establecido en ESE repo (no
  mezclar 2 y 4 espacios en el mismo archivo, por ejemplo).
- **En `src/shared/`** (lo único que literalmente se copia entre ambos
  repos): usar el estilo del servidor (`/* */` + historial de cambios al
  final), porque `z21_protocol.h` original es de ahí y así la copia se ve
  igual en los dos sitios sin importar en cuál de los dos repos se edite
  primero. `src/shared/z21_lan_protocol.h` de este repo ya sigue ese
  criterio.
- Si algún día se decide unificar el resto (2 vs 4 espacios, etc.), que
  sea una decisión explícita y de una sola vez con `clang-format`, no ir
  arrastrándola archivo a archivo — un refactor de formato puro mezclado
  con cambios funcionales dificulta muchísimo el `git blame`/revisión.

## Patrón que el servidor tiene y este repo podría adoptar

**Historial de cambios por archivo.** El servidor cierra cada header no
trivial con un bloque tipo:

```c
// - v0.9 (2026-08-03): ...qué cambió y por qué, con referencia a la
//   decisión relevante de AGENT.md si aplica...
```

Esto es complementario (no sustituye) al checklist de `AGENT.md` de este
repo: el checklist dice QUÉ está hecho hoy; el historial por archivo dice
CUÁNDO y POR QUÉ cambió una decisión concreta, sin tener que bucear en
`git log` con `git blame` fichero a fichero. Ya se aplicó este criterio en
`src/shared/z21_lan_protocol.h` (ver su propio historial al final). Vale
la pena extenderlo a otros headers de `core/` si este proyecto empieza a
acumular decisiones de diseño no evidentes por sí solas (como ya le pasó
al servidor con el framing Mega↔ESP, ver su `AGENT.md`).

## Patrón que este repo tiene y el servidor podría adoptar

**Conexión WiFi no bloqueante.** `esp8266_wifi.ino::connectWiFi()` bloquea
el `loop()` del ESP hasta 10 s por cada una de las 3 redes guardadas
(`delay(200)` dentro de un `while`), hasta 30 s en el peor caso. Este
proyecto resolvió el mismo problema con `app/WifiConnectionManager`
(estado + `millis()`, nunca `delay()`) precisamente porque bloqueaba el
`setup()`/`loop()` mientras la pantalla táctil intentaba arrancar. No sé
si en el servidor importa igual (el Mega es quien lleva la lógica crítica
de tiempo real, no el ESP), pero si el Mega interpreta la falta de
heartbeat del ESP durante esos 30 s como "está caído" cuando en realidad
solo está conectando, podría valer la pena portar el mismo patrón. No lo
he tocado — es una sugerencia, no un cambio aplicado.
