# Plan de desarrollo

## Hecho

- Arquitectura en capas con interfaces (`core/`) desacoplando dominio y UI
  de la infraestructura concreta (Z21/UDP, ILI9341, XPT2046).
- Constructor/parser de paquetes `Z21Protocol` para: velocidad/dirección
  de loco, funciones, desvíos (con secuencia Activate/Deactivate correcta
  según spec), track power, parada de emergencia global, suscripción a
  broadcast, y **parseo de `LAN_X_LOCO_INFO` entrante**.
- Cuatro pantallas funcionales: velocidad (`ThrottleScreen`), funciones
  F0-F11 (`FunctionsScreen`), desvíos (`TurnoutScreen`) y selección de
  locomotora por teclado numérico (`LocoSelectScreen`).
- **Sincronización de estado:** al seleccionar una loco (o al arrancar) se
  llama a `requestLocoInfo()`, que además suscribe al throttle a los
  cambios futuros de esa loco. Si otro throttle/handset la mueve, el
  callback registrado con `setLocoInfoCallback()` actualiza `Locomotive`
  y repinta `ThrottleScreen` si es la pantalla visible.
- Raíz de composición (`main.cpp`) conectando todo por inyección de
  dependencias.
- Ajustes en pantalla: calibración de touch con detección automática de
  ejes (`TouchCalibrationScreen`) y conexión WiFi sin credenciales
  hardcodeadas, con hasta 3 redes guardadas, reintento no bloqueante y
  portal cautivo de respaldo (`app/WifiConnectionManager`, `EspWebPanel`).
- Panel de control por navegador (`EspWebPanel`, servidor HTTP SIEMPRE
  activo, no solo durante el portal cautivo): control de locomotora y
  desvíos, IP de la central, y un sniffer del tráfico Z21 reciente,
  desactivado por defecto
  (`IPacketSniffer`/`ISnifferLog`/`RingBufferPacketSniffer`), más
  autenticación HTTP Basic opcional configurable desde `/auth` (sin
  nada hardcodeado: sin configurar, el panel queda abierto).
- **Encoder rotativo con pulsador** (`IRotaryEncoderInput`/
  `EspRotaryEncoderInput`, cuadratura 4x por interrupción). Fase 1:
  `ThrottleScreen` (giro = velocidad fina, pulsación = parada de
  emergencia de la loco activa). DT/BTN comparten pines con `Serial`
  (RX/TX): ver `SERIAL_DEBUG` en `PinConfig.h`.
- **Seta de parada de emergencia física** (`IEmergencyStopButton`/
  `EspEmergencyStopButton`, `PIN_ESTOP`=D4), separada del pulsador del
  encoder: llama a `emergencyStopAll()` (parada global de la vía),
  consumida al principio de `loop()` sin pasar por `ScreenManager` para
  que funcione sea cual sea la pantalla activa. Cableada **NO** (no NC)
  por una restricción física del ESP8266 (D4=GPIO2 es pin de arranque) —
  a diferencia del mismo botón en Z21-Mega-GateWay, que sí es NC/fail-safe;
  ver `docs/03-pinout-y-calibracion.md` para el detalle completo.
- **Encoder rotativo, fase 2 (navegación genérica por menús):**
  `ui/EncoderMenu.h`, ayuda reutilizable que da navegación por encoder a
  `SettingsScreen`, `FunctionsScreen`, `TurnoutScreen`, `WifiListScreen`,
  `Z21HostScreen`, `WifiKeyboardScreen` y `LocoSelectScreen` sin duplicar
  lógica: cada pantalla sigue dibujando sus propios botones y solo declara
  un array de rects "focuseables" (mismo orden que su `onTouch()`); girar
  mueve un marco de foco (con wrap-around), pulsar sintetiza un
  `TouchPoint` en el centro del item focuseado y lo pasa al `onTouch()` de
  la propia pantalla — tocar con el dedo y navegar con el encoder acaban
  siempre en el mismo sitio. `TouchCalibrationScreen` queda fuera a
  propósito (su función es calibrar el touch a partir de coordenadas
  reales, un sustituto por encoder no tendría sentido ahí).
- **Locomotoras recientes:** `LocoSelectScreen` ahora arranca en una lista
  de hasta `ISettingsStore::kMaxRecentLocos` (4) direcciones usadas
  recientemente (más reciente primero, un toque para reseleccionar), con
  opción de "+ Nueva dirección" para el teclado numérico de siempre.
  Persistido en LittleFS (`/recentlocos.cfg`, sin SD — ver decisión más
  abajo), actualizado automáticamente en cada selección
  (`main.cpp::selectLoco`, deduplicado, MRU). Deliberadamente SIN
  nombres personalizados (solo "Loco #123"): habría exigido generalizar
  `WifiKeyboardScreen` a un teclado de texto reutilizable, fuera de
  alcance por ahora (YAGNI).
- **Cambiar de locomotora también desde la web** (`/loco` en
  `EspWebPanel`): mismas "recientes" que en la pantalla táctil (misma
  fuente en LittleFS), más un campo para escribir una dirección nueva.
  `EspWebPanel` no duplica la lógica de "qué significa cambiar de loco"
  (recordar como reciente + pedir estado real): recibe un
  `ChangeLocoCallback` por constructor apuntando a
  `main.cpp::selectLoco()`, la misma función que ya usaba
  `onLocoAddressChosen()` (pantalla táctil) — un único sitio de verdad,
  dos orígenes posibles.
- **Favoritos con nombre, solo por web** (`/favorites` en `EspWebPanel`,
  `ISettingsStore::FavoriteLoco`/`loadFavoriteLocos`/`saveFavoriteLocos`,
  `/favlocos.cfg` en LittleFS): a diferencia de "recientes" (automático,
  sin nombre, pensado para caber en la pantalla táctil sin scroll),
  favoritos es 100% manual — añadir/renombrar/borrar, hasta
  `ISettingsStore::kMaxFavoriteLocos` (12, sin la restricción de la
  pantalla física porque la web sí hace scroll). La dirección DCC es la
  clave (upsert: guardar con una dirección ya existente la renombra en
  vez de duplicarla). Deliberadamente **sin equivalente en la pantalla
  táctil**: gestionar texto con touch+teclado en 240x320 es incómodo
  comparado con un formulario web, así que no se ha replicado ahí — la
  lista de "recientes" sigue siendo el mecanismo rápido en el propio
  dispositivo.
- **Decisión: sin módulo microSD.** Se evaluó añadir un lector microSD
  para una base de datos de locomotoras (con nombres) inspirada en
  Z21-Mega-GateWay, pero en este D1 mini no queda ningún pin libre para
  su línea CS (ver `docs/03-pinout-y-calibracion.md`): D0-D8/RX/TX están
  todos ocupados por TFT+touch+encoder+seta+backlight. Se optó por
  LittleFS (ya montado, sin hardware nuevo) en su lugar — ver punto
  anterior.
- **Control de señales/accesorios extendidos desde la web** (`/signals`
  en `EspWebPanel`, sección propia junto a Loco/Agujas): `Kind::Simple`
  (2 aspectos, mismo comando que un desvío) y `Kind::Extended`
  (aspectos libres nombre+valor, `LAN_X_SET_EXT_ACCESSORY` según
  RCN-213, gestionados en `/signals/aspects`). Protocolo verificado
  contra la spec oficial v1.13 **y contra el código real del servidor**
  (`Z21-Mega-GateWay`): coincide byte a byte. Persistido en
  `/signals.cfg` (LittleFS). **Ojo:** el servidor (`Z21-Mega-GateWay`
  v1) solo actualiza el estado de accesorios extendidos en RAM — su
  librería XpressNet no puede mandar el paquete DCCext al bus físico
  todavía, así que una señal `Kind::Extended` no mueve nada real en la
  vía hasta que ese repo lo soporte (las `Kind::Simple` sí, comparten
  protocolo con los desvíos). Ver `AGENT.md` para el detalle completo.
- **Toda la configuración de red, en caliente desde la web** (excepto
  `Z21_LOCAL_PORT`, dejado fuera a propósito — ver comentario en
  `NetworkConfig.h.example`): AP de respaldo (`/network`, SSID+password
  del propio Access Point) y puerto UDP de la central (junto a la IP en
  `/z21host`). `NetworkConfig.h` pasa a ser solo la semilla del primer
  arranque para TODO, no solo la IP de la central como antes. Estado de
  conexión (WiFi + central) visible en `/`, `/z21host` y `/network`.
  De paso: `Z21_KEEPALIVE_INTERVAL_MS` no se usaba en ningún sitio —
  documentado como pendiente de implementar, no borrado.

## Prioridad alta (siguiente sesión de trabajo)

1. **Verificar pinout físico** contra el hardware real (ver
   `03-pinout-y-calibracion.md`) antes de dar por bueno cualquier build.
2. ~~Calibrar el touch con valores reales de tu unidad~~ — hecho vía
   `Ajustes > Calibrar pantalla` (asistente de 4 esquinas con detección
   automática de ejes intercambiados/invertidos, ver
   `03-pinout-y-calibracion.md`). Sigue pendiente probarlo sobre hardware
   real y confirmar que el resultado es estable entre reinicios.
3. **Probar conexión Z21 real:** confirmar que la central (o DCC-EX en modo
   Z21) responde a `LAN_X_SET_LOCO_DRIVE` y que `LAN_X_LOCO_INFO` llega
   correctamente parseado (revisar por Serial con una loco de prueba). La
   IP ya no hace falta fijarla en `NetworkConfig.h` y recompilar: se
   configura desde `Ajustes > Central Z21` (`Z21HostScreen`), práctico
   para apuntar a una Z21 simulada mientras se prueba sin hardware DCC
   real.
4. **Confirmar la numeración de desvíos** que usa tu central/decoders
   contra la sección "Detalle: LAN_X_SET_TURNOUT" de
   `02-protocolo-z21.md` — la relación entre el número que ve el usuario
   y el `FAdr` real varía por fabricante.

## Prioridad media

5. **Persistir configuración de desvíos** (direcciones y etiquetas) en
   LittleFS en vez de un array fijo en `main.cpp`. Nota: `LittleFsSettingsStore`
   ya existe para touch/WiFi; añadir aquí un método
   `loadTurnouts()/saveTurnouts()` siguiendo el mismo patrón binario simple.
6. ~~Indicador de estado en la UI~~ — hecho: `StatusBar` (no es un `IScreen`,
   ver comentario en `ui/StatusBar.h`) pinta dos chips (WiFi/Z21) en la
   esquina superior derecha de cada pantalla, con estados
   conectando/conectado/portal AP, actualizados desde `main.cpp`.
6b. ~~Credenciales WiFi hardcodeadas~~ — hecho: `WifiConnectionManager`
   (`app/`) prueba hasta 3 redes guardadas en LittleFS de forma NO
   bloqueante (nunca congela la pantalla) y, si ninguna conecta, levanta
   un Access Point + portal cautivo (`EspWebPanel`, HTML gzip
   embebido en `portal_html.h`, ~950 bytes) para configurar una red nueva
   desde el móvil. El único dato de WiFi que sigue hardcodeado es el
   SSID/password de ese AP de respaldo (`AP_PORTAL_SSID/PASSWORD` en
   `NetworkConfig.h`). Pendiente: UI en `SettingsScreen` para ver/borrar
   las redes ya guardadas (`WifiConnectionManager::savedNetworks()` ya
   expone la lista, falta el borrado y la pantalla).
6c. **Panel de control y sniffer por navegador** — hecho: `EspWebPanel`
   dejó de ser exclusivo del modo AP (`begin()`/`handleClient()` corren
   siempre desde `main.cpp`, ver comentario de cabecera de la clase).
   Rutas nuevas: `/control` (velocidad/dirección/F0-F28, misma
   `Locomotive& activeLoco` que la pantalla táctil), `/turnouts`,
   `/z21host` (misma operación que `Z21HostScreen` por navegador) y
   `/sniffer` (últimos 24 paquetes Z21, con el comando decodificado si
   se reconoce el Header/XHeader). **Sin autenticación** — ver pendiente
   de seguridad en `AGENT.md` sección 6 antes de exponerlo fuera de una
   red doméstica de confianza.
7. **LAN_LOGOFF** al apagar/reiniciar, para que la central libere la
   sesión de broadcast limpiamente.
8. **Indicador "busy"** en `ThrottleScreen` cuando `LocoInfo.busyByOtherController`
   es `true` (ya se parsea, falta mostrarlo).

## Prioridad baja / mejoras futuras

9. **Tests unitarios de `Z21Protocol`** con un `FakeUdpTransport` que
   capture los bytes enviados y los compare contra vectores de prueba
   conocidos (ver ejemplos de paquetes en la especificación oficial).
10. Soporte de **múltiples locomotoras activas** (no solo una global).
11. Migrar de `Adafruit_ILI9341` a `TFT_eSPI` si se necesita más
    rendimiento gráfico (requiere solo reescribir `Ili9341Display`,
    gracias a `IDisplay`).
12. Soportar el modo 14/28 pasos de velocidad en `tryParseLocoInfo()`
    (hoy se asume siempre 128 pasos, que es el único modo que este
    proyecto *envía*, pero la loco podría estar configurada distinto en
    la central).
13. ~~Parsear `LAN_X_TURNOUT_INFO`~~ hecho: `Z21Protocol::tryParseTurnoutInfo()`
    + `ICommandStationClient::setTurnoutInfoCallback()`. También añadidos
    `tryParseTrackPower()`/`tryParseStopped()` (broadcasts globales de vía),
    de momento solo trazados por Serial en `main.cpp` — falta indicador
    visual (ver `AGENT.md`, sección 6). Queda pendiente `LAN_SYSTEMSTATE_
    DATACHANGED` (corto circuito, modo de programación) — requiere pedir
    también `BCFLAG_SYSTEMSTATE` (0x00000100), no solo `BCFLAG_BASIC`.

## Cómo continuar con un agente de IA

Si retomas este proyecto con Claude Code u otro agente, pídele primero que
lea `AGENT.md` completo y esta lista de pendientes antes de generar código
nuevo, para que respete la arquitectura por capas y no mezcle
responsabilidades entre `core/`, `domain/`, `infrastructure/` y `ui/`.
