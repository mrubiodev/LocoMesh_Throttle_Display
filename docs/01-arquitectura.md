# Arquitectura

## Visión general

```
┌─────────────────────────────────────────────────────────────┐
│                         main.cpp                              │
│              (raíz de composición / DI manual)                │
└───────────────┬───────────────────────────────┬───────────────┘
                │                               │
                ▼                               ▼
        ┌───────────────┐               ┌───────────────┐
        │  ui/screens/   │               │ infrastructure/│
        │  IScreen impls │◄──interfaces──┤  implementaciones│
        └───────┬────────┘               └───────┬────────┘
                │                                │
                ▼                                ▼
        ┌───────────────┐               ┌───────────────┐
        │    core/       │               │    core/       │
        │  interfaces    │               │  interfaces    │
        │ (IDisplay,     │               │ (IUdpTransport)│
        │  ITouchInput,  │               └───────────────┘
        │  IScreen,      │
        │  ICommandStation│
        │  Client)       │
        └───────┬────────┘
                │
                ▼
        ┌───────────────┐
        │    domain/     │
        │ Locomotive,    │
        │ Turnout,       │
        │ Direction      │
        └───────────────┘
```

## Flujo de una acción típica (ejemplo: subir velocidad)

1. El usuario toca el botón "+" en la pantalla táctil.
2. `Xpt2046TouchInput::read()` devuelve un `TouchPoint` con coordenadas ya
   mapeadas a pantalla.
3. `main.cpp` (`loop()`) reenvía ese punto a `ScreenManager::handleTouch()`.
4. `ScreenManager` lo delega a la pantalla activa (`ThrottleScreen::onTouch`).
5. `ThrottleScreen` hace *hit-testing* contra sus botones, detecta que fue
   el de subir velocidad, y llama a `Locomotive::setSpeedStep()` (dominio)
   y luego a `ICommandStationClient::setLocoSpeed()`.
6. `Z21Client::setLocoSpeed()` delega en `Z21Protocol::buildSetLocoDrive()`
   para obtener los bytes exactos del paquete `LAN_X_SET_LOCO_DRIVE`.
7. `Z21Client` envía esos bytes a través de `IUdpTransport::sendPacket()`,
   cuya implementación real (`WiFiUdpTransport`) usa `WiFiUDP` del núcleo
   ESP8266.
8. La central Z21 recibe el paquete UDP y actualiza la señal DCC en la vía.

Ninguna clase de `ui/` o `domain/` conoce UDP, WiFi ni el formato binario
del protocolo: solo hablan contra interfaces (`core/`). Esto permite:

- Cambiar de shield/pantalla sin tocar la UI (reemplazar
  `Ili9341Display`).
- Cambiar de protocolo (p.ej. añadir soporte XpressNet) implementando
  otro `ICommandStationClient` sin tocar ninguna pantalla.
- Testear la lógica de protocolo sin hardware, usando un
  `IUdpTransport` simulado.

## Por qué no se genera DCC directamente desde el D1 mini

El ESP8266 del D1 mini, con el shield TFT ocupando el bus SPI (SCK, MOSI,
MISO) más las líneas de control (TFT_CS, TFT_DC, touch CS/IRQ), deja muy
pocos GPIO libres para bit-banging de precisión de la señal DCC. Además,
las interrupciones de WiFi introducen *jitter* que puede corromper el
timing DCC. Por eso este proyecto asume una central de comandos externa
(Z21 o DCC-EX en modo Z21) que se encarga de generar la señal de vía; el
D1 mini solo actúa como mando remoto por WiFi.

## Aprovisionamiento de WiFi (`app/WifiConnectionManager`)

El diagrama de arriba omite una capa a propósito para no complicarlo:
`app/`, que vive entre `core/` y `main.cpp`. A diferencia de
`infrastructure/` (implementaciones concretas de una interfaz) o `ui/`
(pantallas), `app/WifiConnectionManager` es **política**: coordina varias
interfaces (`IWifiManager`, `ISettingsStore`, `ICaptivePortal`) con reglas
propias del proyecto que no pertenecen a ninguna de ellas por separado.

Flujo completo, sin ninguna credencial hardcodeada salvo el AP de
respaldo:

```
arranque
  │
  ▼
¿hay redes guardadas en LittleFS (ISettingsStore)?
  │                                   │
  no                                  sí
  │                                   │
  ▼                                   ▼
levanta AP + portal cautivo    prueba la 1ª red (beginConnect, no bloquea)
  (EspCaptivePortal, modo         │
   AP_STA: sigue escuchando       ├─ conecta antes de 10s → Mode::Connected
   intentos de estacion)          │
  │                               └─ timeout → prueba la siguiente
  ▼                                            (o AP si no quedan mas)
usuario conecta el movil al AP
y visita cualquier URL → DNSServer
redirige todo a la IP del AP →
portal HTML (gzip, portal_html.h)
  │
  ▼
usuario envía SSID+password (POST /save)
  │
  ▼
WifiConnectionManager::addNetwork()
  guarda en LittleFS + prueba esa
  red YA (sin apagar el AP: modo
  AP_STA) → si conecta, apaga AP
  y portal automaticamente
```

`main.cpp` solo llama a `wifiConnectionManager.begin()` una vez en
`setup()` y a `wifiConnectionManager.update()` en cada `loop()`; ni
`setup()` ni `loop()` bloquean nunca esperando una conexión — la pantalla
(`ThrottleScreen`) es usable desde el primer instante, y `StatusBar`
refleja el estado (conectando/conectado/portal AP) en tiempo real.
