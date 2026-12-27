# LocoMesh_Throttle_Display

Throttle DCC Z21 (D1 mini + LOLIN TFT-2.4)

Mando inalámbrico táctil para controlar locomotoras y desvíos DCC vía
protocolo **LAN Z21** (UDP), sobre LOLIN D1 mini (ESP8266) + LOLIN
TFT-2.4 Touch Shield (ILI9341 + XPT2046).

## Ecosistema LocoMesh

Tres proyectos complementarios de un ecosistema de control ferroviario digital, actualmente en desarrollo:

- [LocoMesh-GateWay](https://github.com/mrubiodev/LocoMesh-GateWay) — puente y emulador LAN Z21 (ATmega2560 + ESP8266). El backend actual es de simulación; XpressNet requiere validación física.
- [LocoMesh_Accessories](https://github.com/mrubiodev/LocoMesh_Accessories) — firmware base para nodos de accesorios (Arduino Nano ESP32): desvíos, iluminación y sensores, con especificaciones de módulos adicionales.
- [LocoMesh_Throttle_Display](https://github.com/mrubiodev/LocoMesh_Throttle_Display) — mando inalámbrico con ESP8266 y pantalla TFT táctil, cliente del protocolo LAN Z21/UDP.

La integración y la compatibilidad con hardware real están pendientes de validación.

## Puesta en marcha rápida

1. Abre la carpeta con **PlatformIO** (VS Code + extensión PlatformIO, o
   `pio` CLI).
2. Copia `src/config/NetworkConfig.h.example` a
   `src/config/NetworkConfig.h` y rellena la IP de la central Z21 (el WiFi
   de tu red **no** se configura aquí, ver paso 5).
3. Revisa `docs/03-pinout-y-calibracion.md` y verifica el pinout
   contra tu unidad física antes de compilar.
4. `pio run --target upload`
5. Primer arranque sin redes guardadas: el dispositivo levanta un Access
   Point (`AP_PORTAL_SSID`/`AP_PORTAL_PASSWORD` en `NetworkConfig.h`,
   únicos datos de WiFi que siguen hardcodeados). Conecta tu móvil a ese
   AP y abre cualquier web: se te redirige al portal para elegir tu red y
   contraseña (hasta 3 redes guardadas, con reintento automático). También
   puedes hacerlo desde la propia pantalla táctil: `Ajustes > WiFi`.
6. En cuanto haya IP (por el AP o por tu red normal), el panel de control
   por navegador está disponible en `http://<ip-del-dispositivo>/`:
   control de locomotora y desvíos, sniffer del tráfico Z21 reciente y la
   IP de la central, sin pasar por la pantalla táctil. Abierto por
   defecto (pensado para una red doméstica de confianza); puedes
   activarle usuario/contraseña desde `/auth` en el propio panel.
7. También hay **encoder rotativo con pulsador** (navegación completa por
   menús, más control directo de velocidad en la pantalla de marcha) y
   una **seta de parada de emergencia** física opcional — ver
   `docs/03-pinout-y-calibracion.md` para el cableado exacto.
8. Desde la web también hay gestión de **locomotoras favoritas**
   (`/favorites`) y **señales/accesorios extendidos** (`/signals`,
   simples de 2 aspectos o multiaspecto) — pensadas para el navegador,
   no tienen equivalente en la pantalla táctil.

## Documentación

- [`AGENT.md`](./AGENT.md) — arquitectura, principios SOLID aplicados y
  reglas antes de modificar el código. **Léelo primero.**
- [`docs/01-arquitectura.md`](./docs/01-arquitectura.md)
- [`docs/02-protocolo-z21.md`](./docs/02-protocolo-z21.md)
- [`docs/03-pinout-y-calibracion.md`](./docs/03-pinout-y-calibracion.md)
- [`docs/04-plan-de-desarrollo.md`](./docs/04-plan-de-desarrollo.md)
- [`docs/05-convenciones-compartidas-con-servidor.md`](./docs/05-convenciones-compartidas-con-servidor.md)
  — qué patrones comparte (y en qué difiere mecánicamente) con
  [LocoMesh-GateWay](https://github.com/mrubiodev/LocoMesh-GateWay), el
  servidor/emulador Z21 al que este throttle se conecta.


## Organización del proyecto

Candidata de importación 26.12.027; el firmware sigue sin modificarse. `DCC_Lolin_Display_old` es el precursor, no otro producto. El ejemplo contiene una dirección reservada para documentación y una clave de ejemplo: establece valores locales antes de compilar para uso real. No publiques `NetworkConfig.h`. El panel y Z21 UDP están previstos para una LAN de confianza; no exponer a Internet. La compilación y control físico necesitan validación independiente.
