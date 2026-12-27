# Pinout y calibración de touch

## Mapeo de pines (LOLIN TFT-2.4 Touch Shield sobre D1 mini)

Fuente: documentación oficial Wemos/Lolin + ejemplos de fabricante para
`Adafruit_ILI9341`/`TFT_eSPI`. Valores centralizados en
`src/config/PinConfig.h`.

| Señal      | Pin D1 mini | GPIO   | Notas                                    |
|------------|-------------|--------|--------------------------------------------|
| SCK        | D5          | GPIO14 | Bus SPI por hardware, fijo                  |
| MOSI (SI)  | D7          | GPIO13 | Bus SPI por hardware, fijo                  |
| MISO (SO)  | D6          | GPIO12 | Bus SPI por hardware, fijo                  |
| TFT_CS     | D0          | GPIO16 | Chip select del display                     |
| TFT_DC     | D8          | GPIO15 | Data/Command del display                    |
| TFT_RST    | -1          | -      | Compartido con el reset del D1 mini          |
| TFT_LED    | D1          | GPIO5  | Backlight (PWM). **No usar D3** (touch CS)   |
| TOUCH_CS   | D3          | GPIO0  | Chip select del touch XPT2046                |
| ENCODER_CLK| D2          | GPIO4  | Fase A del encoder rotativo                  |
| ENCODER_DT | RX          | GPIO3  | Fase B. **Compartido con Serial RX** — ver `SERIAL_DEBUG` en `PinConfig.h` |
| ENCODER_BTN| TX          | GPIO1  | Pulsador (a GND, `INPUT_PULLUP`). **Compartido con Serial TX** |
| ESTOP      | D4          | GPIO2  | Seta de emergencia, **NO** (no NC, ver nota abajo), `INPUT_PULLUP`. Mismo pin que ocuparía T_IRQ del touch (no usado, ver más abajo) |

**Encoder y depuración por USB son mutuamente excluyentes:** con el
encoder cableado a RX/TX (estado normal), `Serial.begin()` no se llama
(`SERIAL_DEBUG` sin definir en `PinConfig.h`, ver comentario junto a los
`#define PIN_ENCODER_*`). Depura por `EspWebPanel` (`/sniffer`, y los
logs que se añadan ahí) en el día a día; solo para sesiones puntuales por
USB, desconecta físicamente DT/BTN del encoder, define `SERIAL_DEBUG` y
reflashea.

**Seta de emergencia — cableado NO, no NC:** D4/GPIO2 es un pin de
arranque del ESP8266 (tiene que estar en HIGH al hacer boot/reset). Una
seta real es NC (normalmente cerrada, se abre al pulsarla) y es lo más
seguro — así se hizo en el proyecto hermano Z21-Mega-GateWay — pero aquí
NC dejaría el pin en LOW en reposo y el ESP no arrancaría con la seta
conectada. Por eso va al revés: **NO** (normalmente abierta) con
`INPUT_PULLUP` — reposo = HIGH (vía pull-up, cumple el arranque), pulsar
= GND. Contrapartida real: un cable cortado o un conector suelto se
queda en HIGH (como "no pulsada") y el fallo pasa desapercibido, al
revés que con NC. Es una limitación de esta placa (GPIO2), no una
elección — si es crítico tener el fail-safe de verdad, la alternativa es
un expansor de E/S (I2C o SPI) con un pin sin restricción de arranque.

### Cómo verificar el pinout en tu unidad física

El shield tiene varias revisiones y el silkscreen de tu placa (visible en
las fotos: `RST DC CS SCK SI SO CS BSY IRQ 3V LED GND`) puede no coincidir
exactamente con la documentación genérica. Antes de dar por buenos estos
valores:

1. Con la placa desconectada de alimentación, usa un multímetro en modo
   continuidad entre cada pin del header inferior (donde va soldado el
   D1 mini) y las pistas que llegan al controlador ILI9341/XPT2046.
2. Alternativamente, sube el sketch de ejemplo `graphicstest` de
   `Adafruit_ILI9341` con los pines de este documento; si la pantalla no
   responde o se ve corrupta, prueba las variantes documentadas en el
   hilo de GitHub `Bodmer/TFT_eSPI#413` (hay reportes de placas con
   `TFT_CS`/`TFT_DC` intercambiados según el lote de fabricación).

### Ojo con los clones del D1 mini: las etiquetas D0-D8 no son universales

Todo lo de arriba asume que "D2" en tu placa físicamente es GPIO4, "D4" es
GPIO2, etc. — el mapeo estándar Wemos/Lolin D1 mini, que es el que usa
`platformio.ini` (`board = d1_mini`) para traducir las macros `D0`..`D8`
del código. Ese mapeo lo define el **paquete de Arduino core** según la
placa seleccionada, NO el hardware en sí: si tu unidad es un clon con la
distribución de pines realmente distinta a la de un Wemos/Lolin genuino
(pasa, aunque no es lo más común — más frecuente es que el clon sea
pin-compatible y solo cambie la calidad de fabricación o el chip USB-serie),
las macros `D0..D8`/`RX`/`TX` de `PinConfig.h` apuntarían a un GPIO
distinto del que crees, y ningún cambio de software lo arregla.

Tabla de referencia del mapeo ESTÁNDAR (el que asume este proyecto):

| Macro | GPIO | Macro | GPIO |
|-------|------|-------|------|
| D0    | 16   | D5    | 14   |
| D1    | 5    | D6    | 12   |
| D2    | 4    | D7    | 13   |
| D3    | 0    | D8    | 15   |
| D4    | 2    | RX    | 3    |
| A0    | ADC0 | TX    | 1    |

**Cómo comprobarlo sin multímetro, usando lo que ya funciona:** si la
pantalla se ve bien y el touch registra algo (aunque esté mal calibrado,
ver más abajo), eso ya confirma que SCK/MOSI/MISO/D0/D8/D3 están bien
mapeados — con cualquiera de esos mal asignado, el ILI9341/XPT2046
sencillamente no arrancarían (pantalla en blanco o basura). Los pines más
fáciles de tener mal sin que se note a simple vista son los que no
"fallan visiblemente": D1 (backlight — si estuviera mal, el brillo
simplemente no respondería, fácil de confundir con "siempre encendido a
3.3V"), D2/RX/TX (encoder — si el giro no cambia nada o el pulsador no
responde, sospecha primero de esto) y D4 (seta/E-stop — si nunca
dispara, o dispara sola, sospecha de esto). Si alguno de esos tres grupos
falla de forma consistente tras descartar el software, es el momento de
sacar el multímetro y comprobar continuidad entre el pin fisico etiquetado
y el GPIO real del chip ESP8266 (con el datasheet/pinout del propio
módulo ESP-12F, no del D1 mini) en vez de asumir el mapeo estándar de la
tabla de arriba.

## Calibración del touch (XPT2046)

**Actualización:** ya no hace falta editar constantes y recompilar. Desde
`Ajustes > Calibrar pantalla` (menú accesible con el botón "Ajustes" de
`ThrottleScreen`) se ejecuta un asistente de 4 pasos que:

1. Pide tocar las cuatro esquinas de la pantalla (arriba-izq, arriba-der,
   abajo-izq, abajo-der).
2. A partir de esas cuatro lecturas **crudas** (`TouchPoint::rawX/rawY`,
   sin procesar), deduce automáticamente:
   - Si los ejes están intercambiados (`swapAxes`): compara cuánto varía
     `rawX` y cuánto varía `rawY` al moverse en horizontal entre esquinas.
     El eje que más varía es el que realmente corresponde a la X de
     pantalla.
   - Si cada eje está invertido (`invertX`/`invertY`): comprueba si el
     valor crudo crece en el sentido esperado (izq→der para X, arriba→abajo
     para Y).
   - El rango `[min,max]` real de cada eje, una vez aplicada la corrección
     anterior.
3. Aplica la calibración de inmediato (`ITouchInput::setCalibration`) y la
   persiste en LittleFS (`ISettingsStore::saveTouchCalibration`), así que
   sobrevive a un reinicio y no requiere volver a flashear.

Esto sustituye al procedimiento manual (imprimir por Serial, anotar
mín/máx, editar `Xpt2046TouchInput.h`) descrito en versiones anteriores de
este documento — el asistente hace exactamente ese cálculo, pero también
para los casos de ejes cruzados/invertidos, que antes había que corregir
a mano con `TOUCH_SWAP_AXES`/`TOUCH_X_INVERT`/`TOUCH_Y_INVERT`.

Los macros `TOUCH_SWAP_AXES`/`TOUCH_X_INVERT`/`TOUCH_Y_INVERT` y
`kRawXMin/Max/YMin/Max` (ahora campos de `TouchCalibration` con el mismo
valor por defecto) en `PinConfig.h`/`ITouchInput.h` siguen existiendo como
**punto de partida** del primer arranque, antes de que exista una
calibración guardada — útil si prefieres fijarlos a mano sin pasar por el
asistente, o como referencia de qué valores tenía tu unidad antes de
calibrar.

### Nota sobre el modo de touch (sondeo vs. interrupción)

`Xpt2046TouchInput` usa modo de sondeo puro (`tirq=255` en el constructor
de `XPT2046_Touchscreen`), **no** modo por interrupción. En varias unidades
del shield LOLIN TFT la línea `T_IRQ` no está correctamente enlazada o es
inestable, lo que hacía que `tirqTouched()` devolviera `false`
permanentemente y la pantalla pareciera no reaccionar al touch en
absoluto. Si tu unidad sí tiene `T_IRQ` fiable y quieres ahorrar los
sondeos por SPI (menor consumo/latencia), puedes volver a pasar
`PIN_TOUCH_IRQ` al constructor y comprobar `tirqTouched() && touched()`
en `read()` — pero antes verifica con un osciloscopio o con
`digitalRead(PIN_TOUCH_IRQ)` que la línea cambia de estado al tocar.
