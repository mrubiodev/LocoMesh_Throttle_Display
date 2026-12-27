#!/usr/bin/env python3
"""
Regenera src/infrastructure/network/portal_html.h a partir de tools/portal.html.

Uso (tras editar tools/portal.html):
    python3 tools/generate_portal_html_h.py

Comprime con gzip -9 y vuelca los bytes como array PROGMEM, para que
EspCaptivePortal sirva el portal cautivo sin gastar RAM/flash de mas
(ver comentario en el .h generado).
"""
import gzip
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC_HTML = ROOT / "tools" / "portal.html"
OUT_HEADER = ROOT / "src" / "infrastructure" / "network" / "portal_html.h"


def main():
    html_bytes = SRC_HTML.read_text(encoding="utf-8").encode("utf-8")
    gz_bytes = gzip.compress(html_bytes, compresslevel=9, mtime=0)

    lines = []
    for i in range(0, len(gz_bytes), 16):
        chunk = gz_bytes[i:i + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    body = "\n".join(lines)

    header = f"""#pragma once

#include <Arduino.h>
#include <pgmspace.h>

// ============================================================================
// portal_html.h (GENERADO por tools/generate_portal_html_h.py, no editar a mano)
//
// HTML del portal cautivo de configuracion WiFi, comprimido con gzip y
// embebido como array de bytes en PROGMEM (flash), para no consumir RAM ni
// espacio de sketch de mas: {len(html_bytes)} bytes de HTML sin comprimir -> {len(gz_bytes)} bytes gzip.
//
// EspCaptivePortal lo sirve tal cual con la cabecera "Content-Encoding:
// gzip" (ver EspCaptivePortal::handleRoot): cualquier navegador moderno lo
// descomprime solo, sin coste de CPU/RAM en el ESP8266.
//
// Fuente editable: tools/portal.html. Tras editarlo, regenera este fichero
// con: python3 tools/generate_portal_html_h.py
// ============================================================================
const uint8_t PORTAL_HTML_GZ[] PROGMEM = {{
{body}
}};
const size_t PORTAL_HTML_GZ_LEN = {len(gz_bytes)};
"""
    OUT_HEADER.write_text(header)
    print(f"OK: {len(html_bytes)} bytes -> {len(gz_bytes)} bytes gzip -> {OUT_HEADER}")


if __name__ == "__main__":
    main()
