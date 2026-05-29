# 02 - Guia Firmware (detalle)

## Stack
- Hardware objetivo: Waveshare ESP32-C6-Touch-LCD-1.47
- MCU: ESP32-C6
- UI: LVGL 8
- LCD: ST7789 (driver custom)
- Touch: AXS5106L
- Build: PlatformIO + Arduino framework

## Archivos clave
- `src/main.cpp`: logica principal UI + parser serial + touch gestos
- `src/Display_ST7789.cpp`: init panel, rotacion, clear
- `src/LVGL_Driver.cpp`: glue LVGL display/touch
- `platformio.ini`: board/libs/build flags

## Pantallas
- `YT` (YouTube)
- `MON` (Monitor sistema)
- `CLD` (Claude usage)

## Comandos serial entrantes
- `YT;...`: estadisticas YouTube y modo
- `SYS;...`: CPU/RAM/Disco/uptime y vistas
- `CLD;...`: porcentajes y reset Claude
- `THMS/THMD/THME`: miniatura RGB565
- `SCR;ID=YT|MON|CLD`: cambiar pantalla
- `CFG;ROT=0|1`: rotar 180
- `QRY;`: solicita estado actual

## Respuesta de estado
- `STA;SCR=...;MODE=...;MODE3=...;ROT=...;CPUV=...;SRC=...`

## Touch
- Tap corto:
  - YT: cambia modo visual
  - MON: cicla animal
- Swipe horizontal: cambia de pantalla

## Cambio reciente importante
Para `ROT` se limpio la pantalla antes y despues de rotar para evitar residuos:
- `LCD_ClearBlack()`
- `LCD_SetRotate180(...)`
- `LCD_ClearBlack()` + refresh UI

## Compilar y subir
- `pio run`
- `pio run -t upload --upload-port COMx`
