#pragma once

// ============================================================================
// PinConfig.h
// Mapeo fisico de pines del LOLIN TFT-2.4 Touch Shield sobre el D1 mini.
//
// Fuente: documentacion oficial Wemos/Lolin (wiki.wemos.cc) + verificacion
// contra el silkscreen de la placa fisica:
//   RST DC CS SCK SI SO CS BSY IRQ 3V LED GND
//
// IMPORTANTE: existen varias revisiones del shield (V1.0.0) con distinto
// pinout para TS_IRQ / TS_BUSY. Antes de compilar, verifica con un tester
// de continuidad que estos valores coincidan con tu unidad. Los pines SPI
// por hardware (SCK/MOSI/MISO) del ESP8266 son fijos y NO se pueden mover.
// ============================================================================

// --- Bus SPI por hardware (compartido entre TFT y touch) ---
#ifndef PIN_SPI_SCK
#define PIN_SPI_SCK   D5   // GPIO14 - fijo por hardware (HSPI CLK)
#endif
#ifndef PIN_SPI_MOSI
#define PIN_SPI_MOSI  D7   // GPIO13 - fijo por hardware (HSPI MOSI / SI)
#endif
#ifndef PIN_SPI_MISO
#define PIN_SPI_MISO  D6   // GPIO12 - fijo por hardware (HSPI MISO / SO)
#endif

// --- Control de la pantalla ILI9341 ---
#define PIN_TFT_CS    D0   // GPIO16 - chip select del display
#define PIN_TFT_DC    D8   // GPIO15 - data/command
#define PIN_TFT_RST   -1   // -1 = compartido con el RST del D1 mini (no hay pin dedicado)
#define PIN_TFT_LED   D1   // GPIO5  - backlight (PWM dimming). NO usar D3, esta ocupado por touch CS.

// --- Control del touch resistivo XPT2046 ---
#define PIN_TOUCH_CS   D3  // GPIO0  - chip select del touch
// TS_IRQ / TS_BUSY: Xpt2046TouchInput usa sondeo puro por SPI (pin IRQ=255
// en su constructor) a proposito -- en las unidades LOLIN TFT de este
// proyecto la linea T_IRQ no iba fiable (ver docs/03-pinout-y-calibracion.md),
// asi que no hay PIN_TOUCH_IRQ aqui. D4/GPIO2 (donde iria fisicamente
// T_IRQ en el shield) se REUTILIZA abajo para PIN_ESTOP: si tu unidad
// tiene ese cable soldado a D4, desconectalo antes de cablear la seta ahi.

// --- Geometria de pantalla ---
#define SCREEN_WIDTH   240
#define SCREEN_HEIGHT  320
#define SCREEN_ROTATION 0   // ajustar segun orientacion deseada (0-3)

// Rotacion del touch XPT2046. Ajustar independientemente de la pantalla
// si la calibracion de coordenadas no coincide con la orientacion visual.
#define TOUCH_ROTATION SCREEN_ROTATION

// Si el touch mapea ejes intercambiados o invertidos, habilita estas opciones
// según tu unidad física. Nota: estos valores solo se usan como PUNTO DE
// PARTIDA (ver constructor de Xpt2046TouchInput) — en cuanto se ejecuta el
// asistente Ajustes > Calibrar pantalla, o hay una calibración guardada en
// LittleFS, la calibración persistida los sustituye por completo y no hace
// falta recompilar para corregir la orientación del touch.
#define TOUCH_SWAP_AXES  false
#define TOUCH_X_INVERT   false
#define TOUCH_Y_INVERT   false

// --- Debug por USB (Serial) ---
// APAGADO por defecto: Serial usa GPIO1(TX)/GPIO3(RX), los MISMOS pines
// fisicos que el encoder rotativo de abajo (PIN_ENCODER_DT/PIN_ENCODER_BTN).
// No pueden convivir electricamente: con el encoder cableado a RX/TX,
// activar Serial.begin() metera ruido en la lectura del encoder (y
// viceversa, el chip USB-serial peleara con el encoder por esos pines).
//
// Flujo normal de depuracion: por la web (ver EspWebPanel, /sniffer y
// futuros logs) con el encoder conectado como siempre. Solo para sesiones
// puntuales de depuracion por USB: desconecta fisicamente los 2 cables de
// DT/BTN del encoder de RX/TX, define SERIAL_DEBUG aqui (o con
// build_flags = -DSERIAL_DEBUG en platformio.ini) y reflashea. Vuelve a
// comentarlo/quitarlo y a conectar el encoder al terminar.
// #define SERIAL_DEBUG

// --- Encoder rotativo con pulsador (tipo KY-040) ---
// Unicos pines realmente libres en el D1 mini con este shield montado
// (ver cabecera de este fichero: SPI+TFT+touch ya ocupan D0/D1/D3-D8).
// D2 es GPIO nativo sin coste; DT/BTN comparten fisicamente RX/TX con el
// UART de depuracion (ver SERIAL_DEBUG arriba) -- unica forma de sacar 3
// pines digitales de esta placa sin un expansor I2C externo.
#define PIN_ENCODER_CLK  D2  // GPIO4  - fase A, dispara la decodificacion en interrupcion
#define PIN_ENCODER_DT   RX  // GPIO3  - fase B. Compartido con Serial RX, ver SERIAL_DEBUG
#define PIN_ENCODER_BTN  TX  // GPIO1  - pulsador (a GND, INPUT_PULLUP). Compartido con Serial TX

// --- Seta de parada de emergencia (fisica, dedicada, distinta del
// pulsador del encoder) ---
// D4/GPIO2 es el UNICO pin que queda libre en esta placa (ver comentario
// junto a PIN_TOUCH_CS arriba: touch va por sondeo puro, no usa T_IRQ).
// IMPORTANTE si tu D1 mini es un CLON: estas macros (D0..D8/RX/TX) las
// traduce el paquete de Arduino core segun la placa seleccionada en
// platformio.ini (board = d1_mini), no el hardware -- si tu clon no es
// pin-compatible con un Wemos/Lolin genuino, D4 podria no ser realmente
// GPIO2 en tu unidad. Ver "Ojo con los clones del D1 mini" en
// docs/03-pinout-y-calibracion.md antes de dar esto por sentado.
//
// GPIO2 es un pin de ARRANQUE del ESP8266: tiene que estar en HIGH
// durante el boot/reset o el modulo no arranca. Eso descarta cablear la
// seta como NC-a-GND (normalmente cerrada, que es lo mas seguro y lo que
// se hizo en Z21-Mega-GateWay para el mismo boton): en reposo dejaria el
// pin en LOW y el ESP no arrancaria con la seta conectada.
//
// Por eso aqui va AL REVES, logica NO (normalmente abierta) con
// INPUT_PULLUP: en reposo el pin esta en HIGH (VCC via pull-up interno,
// cumple el requisito de arranque), pulsar la seta lo lleva a GND
// (FALLING). Contrapartida real, documentada a proposito: esto YA NO ES
// fail-safe frente a un cable cortado o un conector suelto -- si el
// cable de la seta se rompe, el pin se queda en HIGH (igual que "no
// pulsada") y el fallo pasa desapercibido, al reves que en el Mega. Es
// la placa la que impone esta limitacion (GPIO2), no una eleccion de
// diseno: si algun dia se cambia de ESP8266 a un modulo con mas pines
// libres sin restriccion de arranque, revisar si se puede volver a NC.
//
// SEPARADA A PROPOSITO del pulsador del encoder (PIN_ENCODER_BTN): esa
// tecla ya dispara un E-stop de la loco activa (ver
// ThrottleScreen::onEncoderButton()), pero es un pulsador pequeno mas,
// parte de la navegacion normal. La seta es un boton fisico aparte,
// pensado para "parar todo, ya", y llama a
// ICommandStationClient::emergencyStopAll() (parada global de toda la
// via, LAN_X_SET_STOP), no solo a la loco seleccionada.
//
// HARDWARE OPCIONAL: no todas las unidades van a tener la seta montada
// (puede que se anada mas adelante, o que una unidad concreta se quede
// sin ella). ENABLE_ESTOP_BUTTON controla si el firmware la usa o no --
// con INPUT_PULLUP el pin ya es inofensivo si no hay nada conectado (se
// queda en HIGH, igual que "no pulsada"), pero dejarlo detras de esta
// macro deja explicito en el propio codigo que es hardware opcional (no
// asumido) y evita registrar una interrupcion sobre un pin que en esa
// unidad ni siquiera esta destinado a esto. Comenta la linea de abajo
// para compilar SIN seta (ver su uso condicional en main.cpp).
#define ENABLE_ESTOP_BUTTON

#ifdef ENABLE_ESTOP_BUTTON
#define PIN_ESTOP  D4  // GPIO2 - seta NO+pull-up, pulsar = LOW (FALLING). Ver limitacion fail-safe arriba.
#endif
