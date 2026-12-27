# AGENT.md — Guía para agentes y colaboradores

Este documento explica **cómo está organizado el proyecto y qué reglas seguir**
antes de modificarlo. Léelo entero antes de tocar código. Si eres un agente de
IA (Claude Code u otro) trabajando en este repo, estas instrucciones tienen
prioridad sobre tu criterio general de estilo.

## 1. Qué es este proyecto

Firmware para un **throttle DCC inalámbrico**: un LOLIN D1 mini (ESP8266) +
LOLIN TFT-2.4 Touch Shield (ILI9341 + XPT2046) que controla locomotoras y
desvíos hablando el **protocolo LAN Z21** (UDP) contra una central de
comandos compatible (Roco/Fleischmann Z21, o DCC-EX en modo Z21).

El D1 mini **no genera la señal DCC**; solo actúa de mando remoto contra una
central existente. Toda la lógica de vía vive en la central.

## 2. Principios de diseño obligatorios (SOLID)

- **SRP (responsabilidad única):** cada clase hace una cosa. `Z21Protocol`
  solo construye bytes; `Z21Client` solo orquesta envío/recepción;
  `Locomotive`/`Turnout` solo guardan estado; las `*Screen` solo dibujan y
  traducen toques a llamadas de dominio.
- **OCP (abierto/cerrado):** añadir una pantalla nueva = crear una clase que
  implemente `IScreen` e instanciarla en `main.cpp`. **Nunca** modifiques
  `ScreenManager` para soportar un caso nuevo.
- **LSP:** cualquier implementación de una interfaz (`IDisplay`,
  `ICommandStationClient`, etc.) debe ser sustituible sin romper a quien la
  usa. Si `TFT_eSPIDisplay` reemplaza a `Ili9341Display`, el resto del
  código no debe cambiar ni una línea.
- **ISP:** las interfaces son pequeñas y con un propósito concreto
  (`ITouchInput` solo lee touch; no mezclar con `IDisplay`). Si necesitas
  un método nuevo, pregúntate si pertenece a una interfaz existente o si
  merece una interfaz nueva.
- **DIP:** las capas de dominio, `app/` y UI **nunca** importan clases
  concretas de `infrastructure/`. `WifiConnectionManager` (en `app/`) solo
  conoce `IWifiManager`/`ISettingsStore`/`IWebPanel`, nunca
  `EspWifiManager`/`LittleFsSettingsStore`/`EspWebPanel` directamente.
  Solo `main.cpp` (raíz de composición) conoce las implementaciones
  concretas y las conecta por inyección de dependencias vía constructor.

## 3. Estructura de carpetas

```
src/
  config/          Constantes de pines y red (sin lógica)
  domain/          Entidades puras (Locomotive, Turnout, Direction). Sin
                    dependencias de red, UI ni framework Arduino más allá
                    de tipos básicos (String, uint8_t...).
  core/            Interfaces (puertos). Aquí NO hay implementaciones.
  infrastructure/
    network/       Z21Protocol (bytes), Z21Client (orquestación),
                    WiFiUdpTransport (WiFiUDP real), EspWifiManager
                    (WiFi/AP real), EspWebPanel (servidor HTTP+DNS
                    SIEMPRE activo: portal cautivo de configuración WiFi
                    Y panel de control por navegador — control de
                    locomotora/desvíos, sniffer, IP de la central),
                    portal_html.h (HTML gzip embebido del formulario
                    WiFi, generado por tools/generate_portal_html_h.py)
    display/       Ili9341Display, Xpt2046TouchInput (implementaciones
                    concretas de IDisplay/ITouchInput)
    storage/       LittleFsSettingsStore (persistencia de calibración,
                    redes WiFi guardadas, IP de la central, credenciales
                    del panel web y locomotoras recientes)
    diagnostics/   RingBufferPacketSniffer (implementa IPacketSniffer +
                    ISnifferLog: buffer circular en RAM del tráfico Z21
                    reciente, para /sniffer en EspWebPanel)
  app/             Orquestación/política que combina VARIAS interfaces de
                    core/ con lógica propia del proyecto (no es un puerto
                    intercambiable ni un detalle de un driver concreto).
                    Único inquilino actual: WifiConnectionManager (decide
                    qué red probar, cuándo caer a modo AP, etc.). Antes de
                    añadir algo aquí, comprueba que de verdad coordina
                    varias dependencias con una política — si solo llama a
                    una interfaz, probablemente pertenece a main.cpp o a
                    la propia pantalla.
  shared/          Constantes puras (sin lógica) del protocolo LAN Z21
                    que este proyecto comparte EN ESPIRITU con
                    github.com/mrubiodev/Z21-Mega-GateWay (el servidor/
                    emulador Z21 al que este throttle se conecta). Mismo
                    criterio de sincronización manual que ya usa ese repo
                    entre sus propios sketches: no hay include automático
                    entre repos ni toolchains distintos, se copia el
                    archivo y se mantiene igual a mano. Si se añade un
                    comando Z21 nuevo aquí, valorar si el otro repo lo
                    necesita también. Ver `docs/05-convenciones-compartidas-con-servidor.md`
                    para el resto de patrones (WiFi no bloqueante, DIP,
                    persistencia binaria...) que ambos proyectos comparten
                    o podrían compartir.
  ui/
    ScreenManager.h
    StatusBar.h    Componente transversal (no es IScreen), ver seccion 6
    EncoderMenu.h  Navegacion por encoder reutilizable (focus+wrap-around
                    sobre un array de Rect "focuseables" que cada pantalla
                    declara) para pantallas tipo lista/menu/teclado
    screens/       Una clase por pantalla, implementa IScreen
  main.cpp         Raíz de composición (composition root)
docs/     Documentación en español para el usuario/mantenedor
tools/    Scripts auxiliares que NO se compilan (p.ej. regenerar el HTML
          gzip del portal cautivo)
```

## 4. Reglas al añadir código

1. **No importes `WiFiUDP`, `Adafruit_ILI9341`, `XPT2046_Touchscreen`,
   `ESP8266WiFi` ni `LittleFS` fuera de `infrastructure/`.** Si una capa
   superior necesita esos datos, pásalos a través de una interfaz existente
   (`IWifiManager`, `ISettingsStore`, ...) o crea una nueva en `core/`.
2. **No metas lógica de protocolo Z21 fuera de `Z21Protocol`.** Si falta un
   comando (p.ej. `LAN_X_GET_LOCO_INFO` para leer estado), añade un método
   `buildXxx()` ahí, siguiendo el mismo patrón (payload + `wrapXBus`).
3. **Las pantallas (`IScreen`) no se referencian entre sí directamente.**
   La navegación se resuelve con callbacks (`std::function<void()>`)
   inyectados desde `main.cpp`, para que cada pantalla siga siendo testeable
   e independiente.
4. **Todo número mágico de protocolo (headers, offsets, máscaras de bits)
   debe llevar un comentario con la referencia al campo del Z21 LAN
   Protocol Specification.** Ver `docs/02-protocolo-z21.md`.
5. **Antes de asumir un pinout, verifícalo.** El shield TFT-2.4 tiene
   variantes de revisión; los pines de touch IRQ/BUSY en particular pueden
   diferir. Ver `docs/03-pinout-y-calibracion.md`.
6. **No subas `src/config/NetworkConfig.h`** (contiene `AP_PORTAL_PASSWORD`
   y la IP de tu central Z21). Usa `NetworkConfig.h.example` como
   plantilla; el archivo real está en `.gitignore`. Nota: las credenciales
   de TU red WiFi ya no se hardcodean en ningún sitio — se guardan en
   LittleFS (`LittleFsSettingsStore`, fichero `/wifi.cfg`, hasta 3 redes)
   desde `Ajustes > WiFi` o desde el panel web
   (`EspWebPanel`/`WifiConnectionManager`, ver sección 3, accesible en
   `/wifi` tanto en modo AP como una vez conectado a tu red). El único
   dato de WiFi que sigue en `NetworkConfig.h` es el SSID/password del
   Access Point de configuración que el propio dispositivo levanta cuando
   no logra conectarse a ninguna red guardada.

## 5. Cómo probar sin hardware

`IUdpTransport` existe específicamente para poder testear `Z21Client` y
`Z21Protocol` sin un ESP8266 real ni una central conectada: implementa un
transporte simulado (`FakeUdpTransport`) que capture los bytes enviados y
compáralos byte a byte contra el resultado esperado según la especificación
del protocolo. La carpeta `test/` está preparada para este propósito
(PlatformIO Unit Testing / `pio test`).

## 6. Estado actual / pendiente

- [x] **Bug real en producción (reportado): calibración se salía sola tras
      el primer toque.** `TouchCalibrationScreen` comprobaba el botón
      "Cancelar" con `point.x/point.y` (coordenadas YA CALIBRADAS) — con
      una calibración mala/semilla por defecto, cualquier toque físico
      podía traducirse a un `point.x/point.y` que cayera dentro del
      rectángulo de Cancelar, así que el primer toque de la diana casi
      siempre se interpretaba como "cancelar" antes de registrar nada.
      Arreglado quitando ese hit-test por touch: cancelar ahora solo
      funciona por el pulsador del encoder (`onEncoderButton()`, no
      depende de calibración en absoluto — único input fiable en esta
      pantalla). El botón se sigue dibujando pero relabeled ("Cancelar
      (pulsa el mando)") para no sugerir que se puede tocar. Efecto en
      cadena: al salirse sin completar la calibración, la nueva no se
      guardaba, así que la navegación siguiente (p.ej. Ajustes) seguía
      con touch mal calibrado — no era un bug nuevo ahí, era el mismo
      arrastrándose.
- [x] **Bug real en producción (reportado): teclado numérico solapado con
      Cancelar/Guardar en `Z21HostScreen`.** La fila de acción
      (`kCancelRect`/`kConfirmRect`, y=270-310) se solapaba 23px con la
      última fila del teclado (punto/0/borrar, y=251-293 con la
      geometría antigua) — tocar la parte superior de "Cancelar"/
      "Guardar" en realidad activaba el punto/0/borrar. Arreglado
      recalculando el layout completo (`kKeyH` 42→38, gap 5→4,
      `kGridTop` 110→105) para que las 5 filas quepan en los 320px de
      alto sin solaparse. `LocoSelectScreen` NO tenía este bug: su
      teclado reutiliza la última fila para OK/borrar en vez de añadir
      una fila de acción aparte.

- [x] **Primer arranque sin calibrar = va directo a Calibrar pantalla, no
      a ThrottleScreen.** Encontrado en producción: el encoder de
      `ThrottleScreen` está 100% dedicado a velocidad/E-stop (no navega a
      otras pantallas), así que en una unidad recién flasheada, si el
      touch cae muy desviado (normal sin calibrar: la semilla de
      `PinConfig.h` es solo un punto de partida orientativo, cada unidad
      física es distinta), no había NINGUNA forma de llegar a
      Ajustes > Calibrar pantalla — ni por touch (desviado) ni por
      encoder (no navega ahí desde Throttle). `main.cpp::setup()` ahora
      comprueba `hasTouchCalibration` (resultado de
      `settingsStore.loadTouchCalibration()`) y arranca directamente en
      `TouchCalibrationScreen` si es `false`. Esa pantalla ya estaba
      pensada para esto desde el principio (usa `point.rawX/rawY`, nunca
      `point.x/point.y`, así que funciona bien incluso sin calibración
      previa) — el bug era solo la pantalla de ARRANQUE, no el asistente
      en sí.
- [x] **Forzar recalibración desde la web** (`/calibration/reset`,
      `ISettingsStore::clearTouchCalibration`, botón "danger" bien
      visible en el dashboard, no escondido en un submenú): completa el
      punto anterior para el caso en que el touch esté TAN desviado que
      ni siquiera se pueda usar el asistente de calibración con
      confianza. Borra `/touch.cal` de LittleFS y reinicia el ESP
      (`ESP.restart()`, tras `flush()` + `delay(500)` para que la
      respuesta HTTP le llegue al navegador antes del reinicio) — al
      volver a arrancar, `hasTouchCalibration` es `false` y cae
      automáticamente en `TouchCalibrationScreen` (ver punto anterior).
      Sin diálogo de confirmación JS, mismo criterio que el resto de
      botones "danger" de este panel (borrar favoritos/señales): el
      propio clic ya es la confirmación.

- [x] **Configuración de red 100% en caliente, sin recompilar** (salvo
      `Z21_LOCAL_PORT`, ver su propio comentario en
      `NetworkConfig.h.example` sobre por qué se dejó fuera a propósito):
      - AP de configuración de respaldo (`ISettingsStore::
        loadApPortalCredentials`/`saveApPortalCredentials`,
        `/apportal.cfg`): SSID/password configurables desde `/network`
        en `EspWebPanel`. `WifiConnectionManager::setApCredentials()`
        reinicia el AP al momento si estaba activo cuando se cambia.
        `AP_PORTAL_SSID/PASSWORD` de `NetworkConfig.h` son solo la
        semilla del primer arranque, mismo criterio que `Z21_HOST_IP`
        desde siempre.
      - Puerto UDP de la central (`ISettingsStore::loadZ21HostPort`/
        `saveZ21HostPort`, `/z21port.cfg`, fichero separado de
        `/z21host.cfg` para no tocar su formato ya existente):
        configurable junto a la IP en `/z21host`.
      - `EspWebPanel` (infrastructure/) NO depende de
        `WifiConnectionManager` (app/) directamente — regla DIP de la
        sección 2: usa dos callbacks (`ChangeApCredentialsCallback`/
        `GetApSsidCallback`) resueltos en `main.cpp` vía funciones libres
        con reenvío diferido (`changeApCredentials()`/
        `getCurrentApSsid()`, mismo patrón que `selectLoco()` para el
        problema de orden de construcción — `webPanel` se construye
        antes que `wifiConnectionManager`).
      - Estado de conexión (WiFi + central Z21) visible en `/`, `/z21host`
        y `/network` (`EspWebPanel::sendConnectionStatus()`, extraído del
        dashboard para reutilizarlo donde de verdad importa: justo al
        cambiar algo relacionado con la red).
      - **Hallazgo de paso:** `Z21_KEEPALIVE_INTERVAL_MS` estaba definida
        en `NetworkConfig.h.example` pero no se usaba en ningún sitio del
        código — no hay todavía ningún mecanismo de keep-alive
        implementado en `Z21Client`. Documentado en el propio fichero
        como "todavía no implementado" en vez de borrarlo (puede que
        hubiera intención de implementarlo más adelante).

- [x] Panel web para gestionar señales/accesorios extendidos
      ("Loco / Agujas / Señales" en la web — "Otros" queda para más
      adelante, sin diseñar todavía). Protocolo verificado contra la
      spec oficial v1.13 y CONTRASTADO contra el código real del
      servidor (`Z21-Mega-GateWay`, ver sesión de revisión cruzada):
      coincide byte a byte (`X_HEADER_SET_EXT_ACCESSORY`=0x54,
      `X_HEADER_(GET_)EXT_ACCESSORY_INFO`=0x44, mismo formato de
      payload). `ISettingsStore::Signal` (persistencia en
      `/signals.cfg`: dirección RAW sin offset de visualización, label,
      `Kind::Simple`/`Kind::Extended`, lista de aspectos nombre+valor) +
      `/signals` en `EspWebPanel` (alta/baja/control, gestión de
      aspectos en `/signals/aspects` para `Kind::Extended`). Estado en
      vivo (`currentAspectValue`/`currentAspectKnown`) mantenido por
      `main.cpp::onTurnoutInfoReceived` (señales `Simple`, mismo
      protocolo que un desvío) y la nueva `onExtAccessoryInfoReceived`
      (señales `Extended`), sobre un array `signals[]` COMPARTIDO con
      `EspWebPanel` (mismo patrón que `turnouts[]`), sin condición de
      "pantalla activa" (no hay pantalla táctil para señales, la web no
      tiene ese concepto).
      **LIMITACIÓN IMPORTANTE descubierta al revisar el emulador real:**
      en `Z21-Mega-GateWay` v1, `XpressNetTractionBackend::
      setExtAccessory()` SOLO actualiza el estado en RAM del servidor —
      la librería XpressNet que usa (Digital-MoBa/XpressNet) es anterior
      a RCN-213/DCCext y no tiene forma de mandar el paquete "extended
      accessory" al bus físico. Es decir: una señal `Kind::Extended`
      controlada desde `/signals` responde de forma coherente a nivel de
      protocolo Z21 (la app ve el cambio confirmado), pero **no mueve
      nada de verdad en la vía** hasta que el servidor lo soporte. Las
      señales `Kind::Simple` (mismo comando que un desvío) SÍ salen al
      bus real hoy (`XpressNetTractionBackend::setTurnout()` sí llama a
      `XpressNet.setTrntPos()`). Documentado aquí porque es un límite
      del OTRO repo, no de este cliente — nada que arreglar en este lado.

- [x] Interfaces core (`IDisplay`, `ITouchInput`, `ICommandStationClient`,
      `IUdpTransport`, `IScreen`)
- [x] `Z21Protocol`: SET_LOCO_DRIVE, SET_LOCO_FUNCTION, SET_TURNOUT (con
      secuencia Activate/Deactivate correcta), SET_TRACK_POWER, SET_STOP,
      SET_BROADCASTFLAGS, GET_SERIAL_NUMBER, GET_LOCO_INFO,
      parseo de LOCO_INFO entrante
- [x] `Z21Client` + `WiFiUdpTransport`
- [x] `Ili9341Display` + `Xpt2046TouchInput`
- [x] Pantallas: `ThrottleScreen`, `FunctionsScreen`, `TurnoutScreen`,
      `LocoSelectScreen`, `SettingsScreen`, `WifiListScreen`,
      `WifiKeyboardScreen`, `TouchCalibrationScreen`, `Z21HostScreen`
- [x] Sincronización de estado entrante: `requestLocoInfo()` +
      `setLocoInfoCallback()` mantienen `Locomotive` y `ThrottleScreen`
      al día si otro throttle/handset mueve la misma loco
- [x] Calibración de touch persistida en LittleFS (`ISettingsStore` /
      `LittleFsSettingsStore`), con asistente de 4 esquinas que detecta
      automáticamente ejes intercambiados/invertidos
      (`TouchCalibrationScreen`) en vez de constantes fijas
- [x] Conexión WiFi gestionable desde la UI y sin credenciales
      hardcodeadas: `IWifiManager`/`EspWifiManager` (no bloqueante) +
      `ISettingsStore` (hasta 3 redes guardadas) orquestados por
      `app/WifiConnectionManager` (política de reintentos + fallback a
      modo AP). Configurable desde `Ajustes > WiFi` en el dispositivo o
      desde `/wifi` en `EspWebPanel` (HTML gzip embebido en
      `portal_html.h`) al conectarse al AP de respaldo
      (`AP_PORTAL_SSID`/`PASSWORD`, único dato de WiFi hardcodeado)
- [x] Panel de control por navegador (`IWebPanel`/`EspWebPanel`),
      servidor HTTP SIEMPRE activo (no solo durante el portal cautivo, ver
      su propio comentario de cabecera): `/control` (velocidad, dirección,
      F0-F28), `/turnouts`, `/z21host` (misma operación que
      `Z21HostScreen` por navegador) y `/sniffer`
- [x] Sniffer de tráfico Z21: `IPacketSniffer` (escritura, enganchado en
      `Z21Client::send()`/`poll()`) + `ISnifferLog` (lectura, consumida
      por `EspWebPanel`) implementados por
      `infrastructure/diagnostics/RingBufferPacketSniffer` (buffer
      circular de 24 paquetes en RAM, sin asignación dinámica). Decodifica
      el nombre del comando cuando el Header/XHeader se reconoce
      (`shared/z21_lan_protocol.h`). Desactivado por defecto
      (`ISnifferLog::isEnabled()`/`setEnabled()`), se activa desde
      `/sniffer` en `EspWebPanel`
- [x] Indicador visual de conexión WiFi/Z21 en la UI (`ui/StatusBar.h`,
      componente transversal pintado desde `main.cpp`, no un `IScreen`),
      con estados conectando/conectado/portal AP activo
- [x] IP de la central Z21 configurable en caliente desde
      `Ajustes > Central Z21` (`Z21HostScreen`,
      `ICommandStationClient::setHost()`, persistida en LittleFS via
      `ISettingsStore::saveZ21HostIp`) — útil para apuntar a una Z21
      simulada (DCC-EX en modo Z21) sin recompilar cada vez que cambia de
      IP
- [ ] Tests unitarios de `Z21Protocol` con `FakeUdpTransport`
- [ ] Gestionar (ver/borrar) las redes guardadas desde `SettingsScreen`
      (`WifiConnectionManager::savedNetworks()` ya expone la lista; falta
      la UI y un `ISettingsStore::deleteWifiNetwork()` o similar)
- [ ] Probar el portal cautivo en hardware real: deteccion automatica del
      formulario en iOS/Android (rutas `/generate_204`,
      `/hotspot-detect.html`, etc. — de momento solo se cubre con un
      redirect 302 generico en `onNotFound`, suficiente en la mayoria de
      casos pero no siempre dispara el popup automatico del SO)
- [x] Sincronización de estado de desvíos: `Z21Protocol::tryParseTurnoutInfo()`
      + `ICommandStationClient::setTurnoutInfoCallback()` mantienen
      `Turnout`/`TurnoutScreen` al día si otro cliente mueve el mismo
      desvío. También `tryParseTrackPower()`/`tryParseStopped()` para los
      broadcasts globales de vía (de momento solo trazados por Serial, sin
      indicador visual en la UI — ver pendiente de abajo)
- [ ] Parsear `LAN_SYSTEMSTATE_DATACHANGED` (corto circuito, modo de
      programación...) — requiere además pedir `BCFLAG_SYSTEMSTATE`
      (0x00000100) en `SET_BROADCASTFLAGS`, no solo `BCFLAG_BASIC` como ahora
- [ ] Indicador visual de track power / e-stop en la UI (`onTrackPowerChanged`/
      `onEmergencyStopped` en `main.cpp` ya reciben el evento, solo falta
      pintarlo — candidato natural: un tercer chip en `StatusBar`, o un
      color de fondo distinto en `ThrottleScreen`)
- [ ] Probar el asistente de calibración y la conexión WiFi sobre
      hardware real (ver `docs/03-pinout-y-calibracion.md` y
      `docs/04-plan-de-desarrollo.md`)
- [x] `EspWebPanel` con autenticación HTTP Basic opcional
      (`ISettingsStore::loadWebAuth/saveWebAuth`, `/webauth.cfg` en
      LittleFS): SIN configurar (estado de fábrica, nada hardcodeado en
      el firmware) el panel queda abierto igual que antes; se activa
      desde `/auth` en el propio panel, protege todas las rutas salvo
      `/wifi*` (portal cautivo de primer arranque)
- [ ] Medir uso real de RAM/heap con `EspWebPanel` + `RingBufferPacketSniffer`
      + el resto de la app en hardware real (el ESP8266 tiene ~50KB
      utilizables; las páginas dinámicas se envían trozeadas con
      `sendContent()` para no acumular el HTML entero en RAM, pero no se
      ha medido el pico real de heap bajo uso simultáneo de touch + WiFi +
      servidor HTTP)
- [x] Encoder rotativo con pulsador (`IRotaryEncoderInput`/
      `EspRotaryEncoderInput`, decodificación en cuadratura 4x por
      interrupción en `PIN_ENCODER_CLK`/`DT`, pulsador debounced en
      `PIN_ENCODER_BTN`). Fase 1: `ThrottleScreen` (giro = velocidad
      fina, pulsación = parada de emergencia). `IScreen` gana
      `onEncoderRotate()`/`onEncoderButton()` con default no-op. DT/BTN
      comparten físicamente pines con `Serial` (RX/TX): depuración por
      USB requiere desconectar el encoder y compilar con `SERIAL_DEBUG`
      (ver `PinConfig.h`); el flujo normal es depurar por `EspWebPanel`.
- [x] Encoder rotativo, fase 2 (`ui/EncoderMenu.h`): navegación genérica
      por menús en `SettingsScreen`, `FunctionsScreen`, `TurnoutScreen`,
      `WifiListScreen`, `Z21HostScreen`, `WifiKeyboardScreen` y
      `LocoSelectScreen` — cada pantalla declara un array de rects
      "focuseables" (mismo orden que su `onTouch()`), `EncoderMenu` mueve
      un marco de foco y, al pulsar, sintetiza un `TouchPoint` sobre el
      item focuseado hacia el propio `onTouch()` de la pantalla (cero
      lógica de "qué hace cada botón" duplicada). `TouchCalibrationScreen`
      queda fuera a propósito (calibra el touch a partir de coordenadas
      reales, un sustituto por encoder no tiene sentido ahí).
- [x] Locomotoras recientes (`ISettingsStore::loadRecentLocos`/
      `saveRecentLocos`, `/recentlocos.cfg` en LittleFS): `LocoSelectScreen`
      arranca en una lista de hasta 4 direcciones usadas recientemente
      (MRU, sin duplicados, `main.cpp::selectLoco`) con opción de
      "+ Nueva dirección" para el teclado de siempre. Sin nombres
      personalizados a propósito (YAGNI, ver comentario en
      `LocoSelectScreen.h`) — solo "Loco #123". Se evaluó y se descartó
      un módulo microSD para esto: no queda pin libre en esta placa para
      su CS (ver `docs/04-plan-de-desarrollo.md` y
      `docs/03-pinout-y-calibracion.md`). También disponible desde la web
      (`/loco` en `EspWebPanel`, mismas recientes, mismo `selectLoco()`
      vía `ChangeLocoCallback` — un único sitio de verdad para "qué
      significa cambiar de locomotora", sea cual sea el origen).
- [x] Favoritos con nombre, solo por web (`/favorites` en `EspWebPanel`,
      `ISettingsStore::FavoriteLoco`, `/favlocos.cfg` en LittleFS):
      añadir/renombrar/borrar hasta 12, dirección DCC como clave (upsert).
      Sin equivalente en la pantalla táctil a propósito — texto por
      touch+teclado es incómodo, la web ya cubre esto mejor.
- [x] Seta de parada de emergencia física (`IEmergencyStopButton`/
      `EspEmergencyStopButton`, `PIN_ESTOP` = D4/GPIO2, el único pin
      libre en esta placa — touch va por sondeo puro, no usa T_IRQ, ver
      `PinConfig.h`). Cableada **NO** (normalmente abierta) con
      `INPUT_PULLUP`, no NC: GPIO2 es pin de arranque del ESP8266 (tiene
      que estar en HIGH al boot), así que NC-a-GND habría impedido
      arrancar con la seta conectada. Contrapartida documentada a
      propósito: NO es fail-safe frente a un cable cortado (a diferencia
      del mismo botón en Z21-Mega-GateWay, que sí es NC) — limitación de
      la placa, no elección de diseño. La ISR solo marca una bandera
      (nunca toca UDP/red desde una interrupción en ESP8266); `loop()`
      la consume LO PRIMERO, antes de WiFi/touch/encoder, y llama a
      `ICommandStationClient::emergencyStopAll()` (parada global de la
      vía, no solo la loco activa — a diferencia del pulsador del
      encoder, que sigue parando solo la loco seleccionada).

Consulta `docs/04-plan-de-desarrollo.md` para el detalle de cada
punto pendiente y su prioridad sugerida.
