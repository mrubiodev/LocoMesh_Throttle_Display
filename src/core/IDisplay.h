#pragma once

#include <Arduino.h>

// Colores basicos independientes de la libreria grafica concreta (RGB565
// se resuelve dentro de la implementacion, p.ej. Ili9341Display).
enum class Color : uint16_t {
    Black, White, Red, Green, Blue, Yellow, Gray, DarkGray, Orange
};

// ============================================================================
// IDisplay (puerto)
//
// La UI (screens) dibuja contra esta interfaz, nunca contra Adafruit_GFX
// directamente. Si el dia de manana se cambia de libreria grafica (p.ej. a
// TFT_eSPI) o de panel, solo se reescribe la implementacion concreta.
// ============================================================================
class IDisplay {
public:
    virtual ~IDisplay() = default;

    virtual bool begin() = 0;
    virtual void clear(Color color = Color::Black) = 0;

    virtual void drawText(int16_t x, int16_t y, const String& text,
                           Color color, uint8_t size = 1) = 0;

    virtual void drawRect(int16_t x, int16_t y, int16_t w, int16_t h,
                           Color color, bool filled = false) = 0;

    virtual void drawButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const String& label, Color fill, Color textColor) = 0;

    virtual uint16_t width() const = 0;
    virtual uint16_t height() const = 0;
};
