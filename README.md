# MiniDash - YouTube Touch Dashboard (ESP32-C6)

[![Release](https://img.shields.io/github/v/release/juanjocastillo/minidash-distribucion?display_name=tag)](https://github.com/juanjocastillo/minidash-distribucion/releases)
[![License Notes](https://img.shields.io/badge/license-notes-blue)](./LICENSE_NOTES.md)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32--C6-orange)](./firmware/platformio.ini)
[![Windows Agent](https://img.shields.io/badge/Agent-Windows%20EXE-2ea44f)](./agent/releases)

Dashboard compacto con pantalla touch para mostrar en tiempo real:
- Estadisticas de YouTube
- Monitor de sistema de una PC
- Uso de Claude

## Hardware objetivo
- **Waveshare ESP32-C6-Touch-LCD-1.47**
- Display ST7789 + touch AXS5106L

## Features
- Pantalla `YouTube`: vistas/suscriptores + vistas/likes/comentarios de video
- Miniatura del video en pantalla
- Pantalla `Monitor de Sistema`: CPU, RAM, Disco, UpTime, con animal animado
- Pantalla `Claude Usage`: uso de sesion y semanal
- Gestos touch:
  - `tap` cambia modo
  - `swipe` izquierda/derecha cambia pantalla
- Rotacion 180 grados corregida (limpieza total antes/despues)

## Estructura del repo
- `firmware/` proyecto PlatformIO para ESP32-C6
- `agent/src/` codigo fuente del agente Windows
- `agent/releases/` EXE listo para usar
- `docs/` documentacion completa (usuario + Codex)
- `tools/` scripts `.bat` para build/upload rapido

## Quickstart (sin programar)
1. Flashear firmware (ver `docs/01_PRIMEROS_PASOS_WINDOWS.md`).
2. Ejecutar `agent/releases/minidash_agent_v1_4_7.exe`.
3. En `Configuracion`: elegir `COM` y `Baudrate 115200`.
4. En `YouTube`: cargar API Key, Channel ID y Video ID.
5. `Guardar` y `Iniciar Auto`.

## Quickstart (desarrollo)
1. Instalar VS Code + PlatformIO + Python 3.10+.
2. Abrir `firmware/` y compilar:
   - `pio run`
3. Subir firmware:
   - `pio run -t upload --upload-port COM10`
4. Agente desde fuente:
   - `cd agent/src`
   - `pip install -r requirements.txt`
   - `python agent.py`

## Protocolo serial (resumen)
- `YT;...`
- `SYS;...`
- `CLD;...`
- `THMS/THMD/THME`
- `SCR;ID=...`
- `CFG;ROT=...`
- `QRY;` / `STA;...`

Detalles: `docs/02_GUIA_FIRMWARE.md` y `docs/03_GUIA_AGENTE.md`.

## Seguridad antes de publicar
- Revisar que no haya API keys/sesiones en configs
- Revisar `LICENSE_NOTES.md`

## Documentacion recomendada
- `docs/00_LEEME_Codex.md` (handoff tecnico)
- `docs/01_PRIMEROS_PASOS_WINDOWS.md` (principiantes)
- `docs/04_TROUBLESHOOTING.md` (fallas comunes)

## Changelog
Ver `CHANGELOG.md`.

## Estado actual
- Agente estable incluido: `v1_4_7`
- Firmware base: `Mini YouTube DashBoard Touch Official`
