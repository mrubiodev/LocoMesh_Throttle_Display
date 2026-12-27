#pragma once

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include "../../core/IDisplay.h"
#include "../../config/PinConfig.h"

// ============================================================================
// Ili9341Display
//
// Implementacion concreta de IDisplay para el panel ILI9341 del shield,
// usando Adafruit_GFX/Adafruit_ILI9341. Si en el futuro se migra a
// TFT_eSPI (mas rapido), solo se reescribe esta clase.
// ============================================================================
class Ili9341Display : public IDisplay {
public:
    Ili9341Display()
        : tft_(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST) {}

    bool begin() override {
        tft_.begin();
        tft_.setRotation(SCREEN_ROTATION);
        pinMode(PIN_TFT_LED, OUTPUT);
        digitalWrite(PIN_TFT_LED, HIGH); // backlight encendido
        return true;
    }

    void clear(Color color = Color::Black) override {
        tft_.fillScreen(toRgb565(color));
    }

    void drawText(int16_t x, int16_t y, const String& text, Color color,
                  uint8_t size = 1) override {
        tft_.setCursor(x, y);
        tft_.setTextColor(toRgb565(color));
        tft_.setTextSize(size);
        tft_.print(text);
    }

    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, Color color,
                  bool filled = false) override {
        if (filled) {
            tft_.fillRect(x, y, w, h, toRgb565(color));
        } else {
            tft_.drawRect(x, y, w, h, toRgb565(color));
        }
    }

    void drawButton(int16_t x, int16_t y, int16_t w, int16_t h,
                     const String& label, Color fill, Color textColor) override {
        drawRect(x, y, w, h, fill, true);
        drawRect(x, y, w, h, Color::White, false); // borde
        // Centrado aproximado del texto (fuente por defecto ~6px/char size1)
        int16_t textX = x + (w / 2) - (label.length() * 3);
        int16_t textY = y + (h / 2) - 4;
        drawText(textX, textY, label, textColor, 1);
    }

    uint16_t width() const override { return tft_.width(); }
    uint16_t height() const override { return tft_.height(); }

private:
    static uint16_t toRgb565(Color color) {
        switch (color) {
            case Color::Black:    return ILI9341_BLACK;
            case Color::White:    return ILI9341_WHITE;
            case Color::Red:      return ILI9341_RED;
            case Color::Green:    return ILI9341_GREEN;
            case Color::Blue:     return ILI9341_BLUE;
            case Color::Yellow:   return ILI9341_YELLOW;
            case Color::Gray:     return 0x8410;
            case Color::DarkGray: return 0x4208;
            case Color::Orange:   return ILI9341_ORANGE;
        }
        return ILI9341_BLACK;
    }

    Adafruit_ILI9341 tft_;
};
