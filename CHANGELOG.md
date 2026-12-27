# Historial

## [26.12.127] - 2026-12-27 (candidata de auditoría, no liberada)

- Validación de DataLen, checksum XOR y estados de tramas Z21; datagramas múltiples limitados.
- Corrección de pasos DCC128 y parada de emergencia dirigida según Z21 v1.13.
- Desactivación de pulsos de desvío sin sobrescritura, repetición ni error por rollover; reintento de envío y destino original.
- Protección del portal WiFi según interfaz y validación de parámetros de control web; sincronización básica del estado local.
- Pruebas nativas de protocolo y transporte simulado; hardware y compilación ESP8266 pendientes.

## [26.12.027] - 2026-12-27 (candidata de importación, no liberada)

- Primera organización del proyecto original, sin alterar su firmware ni configuración local.
- Excluidos binarios, cachés y credenciales locales.
- Sustituido el texto de ejemplo de IP en el panel por una dirección reservada de documentación (sin cambiar la conexión real).
- Prueba offline del portal cautivo y generación gzip reproducible.
- Nombre de repositorio acordado: `LocoMesh_Throttle_Display`.
