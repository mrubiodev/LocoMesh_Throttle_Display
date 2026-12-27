#pragma once

#include "../core/IDisplay.h"
#include "../core/ITouchInput.h"

// ============================================================================
// EncoderMenu
//
// Ayuda reutilizable para dar navegacion por encoder a cualquier pantalla
// que sea "una coleccion de botones rectangulares" (la inmensa mayoria de
// las de este proyecto: listas de ajustes, teclados numericos/QWERTY,
// cuadriculas de funciones). La pantalla sigue dibujando SUS botones como
// siempre (drawButton con sus propios colores/labels); EncoderMenu solo:
//
//   1. sabe cuantos items focuseables hay y donde esta cada uno (Rect),
//      en el mismo orden en que la pantalla ya los recorre en su propio
//      onTouch() (arriba-abajo, izq-dcha -- orden de lectura natural).
//   2. dibuja/borra el marco de foco alrededor del item actual
//      (drawFocusFrame(), estatico: no necesita instancia).
//   3. traduce steps del encoder en "mover el foco" (wrap-around, move()).
//   4. al pulsar el boton del encoder, construye un TouchPoint sintetico
//      en el centro del item focuseado (confirmFocused()) para que la
//      pantalla lo pase a SU PROPIO onTouch() -- mismo camino de codigo
//      que un toque real, cero logica de "que hace cada item" duplicada
//      aqui. Tocar con el dedo y navegar con el encoder acaban siempre en
//      el mismo sitio, ver IScreen::onEncoderButton() en cada pantalla
//      que use esto.
//
// No dibuja los botones en si (eso lo sigue haciendo cada pantalla en su
// drawXxx()), no reserva memoria dinamica (items_ apunta a un array que
// la pantalla duena mantiene vivo, tipicamente un miembro suyo relleno en
// onEnter()) y no sabe nada de lo que representa cada item.
//
// NO es un IScreen ni nada que se registre en ningun sitio: cada pantalla
// que la use la tiene como miembro normal y decide ella misma cuando
// llamar a setItems()/move()/confirmFocused() desde sus propios
// onEnter()/onEncoderRotate()/onEncoderButton().
// ============================================================================
class EncoderMenu {
public:
    struct Item {
        int16_t x = 0, y = 0, w = 0, h = 0;
    };

    // items: array propiedad de la pantalla duena (debe seguir vivo
    // mientras se use esta clase). El foco se resetea al primer item.
    void setItems(const Item* items, uint8_t count) {
        items_ = items;
        count_ = count;
        focus_ = 0;
    }

    void clear() {
        items_ = nullptr;
        count_ = 0;
        focus_ = 0;
    }

    // Mueve el foco 'steps' posiciones (positivo = adelante) con
    // wrap-around y devuelve el item ahora focuseado (nullptr si no hay
    // items). No dibuja nada: la pantalla decide cuando llamar a
    // drawFocusFrame() con el resultado (normalmente: borrar el marco del
    // item anterior, luego dibujar el del nuevo).
    const Item* move(int16_t steps) {
        if (!items_ || count_ == 0) return nullptr;
        int32_t next = (static_cast<int32_t>(focus_) + steps) %
                        static_cast<int32_t>(count_);
        if (next < 0) next += count_;
        focus_ = static_cast<uint8_t>(next);
        return &items_[focus_];
    }

    const Item* current() const {
        return (items_ && count_ > 0) ? &items_[focus_] : nullptr;
    }

    // TouchPoint sintetico en el centro del item focuseado, listo para
    // pasar al onTouch() de la propia pantalla. Si no hay items, devuelve
    // un TouchPoint por defecto (pressed=false, ver ITouchInput.h) que
    // ningun hitTest() real puede casar por accidente.
    TouchPoint confirmFocused() const {
        TouchPoint p;
        const Item* item = current();
        if (!item) return p;
        p.pressed = true;
        p.x = static_cast<int16_t>(item->x + item->w / 2);
        p.y = static_cast<int16_t>(item->y + item->h / 2);
        return p;
    }

    // Estatico a proposito: dibujar el marco no necesita el estado de
    // ESTA instancia, solo el item concreto y si esta focuseado. Se
    // dibuja 3px por fuera del boton para no tapar su texto.
    // focused=false "borra" el marco pintandolo en negro -- valido porque
    // todas las pantallas de este proyecto limpian a Color::Black en
    // onEnter() (convenio compartido, ver cada Screen).
    static void drawFocusFrame(IDisplay& display, const Item& item, bool focused) {
        display.drawRect(static_cast<int16_t>(item.x - 3),
                          static_cast<int16_t>(item.y - 3),
                          static_cast<int16_t>(item.w + 6),
                          static_cast<int16_t>(item.h + 6),
                          focused ? Color::Yellow : Color::Black, false);
    }

private:
    const Item* items_ = nullptr;
    uint8_t count_ = 0;
    uint8_t focus_ = 0;
};
