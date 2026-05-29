# MiniDash - YouTube Touch Dashboard (ESP32-C6)

Dashboard compacto con pantalla touch para mostrar datos en tiempo real de YouTube, estado del sistema de una PC y uso de Claude.

## Hardware objetivo
- **Waveshare ESP32-C6-Touch-LCD-1.47**
- Display ST7789 + touch AXS5106L

## Que hace este proyecto
- Pantalla `YouTube`: vistas/suscriptores + vistas/likes/comentarios de video
- Miniatura del video en pantalla
- Pantalla `Monitor de Sistema`: CPU, RAM, Disco, UpTime, con animal animado
- Pantalla `Claude Usage`: uso de sesion y semanal
- Gestos touch:
  - `tap` cambia modo
  - `swipe` izquierda/derecha cambia pantalla
- Rotacion 180 grados corregida (limpieza total antes/despues)

## Estructura del repo
- `firmware/` Proyecto PlatformIO para ESP32-C6
- `agent/src/` Codigo fuente del agente Windows
- `agent/releases/` EXE listo para usar
- `docs/` Documentacion completa (usuario + Codex)
- `tools/` Scripts `.bat` para build/upload rapido

## Inicio rapido (sin programar)
1. Flashear firmware (ver `docs/01_PRIMEROS_PASOS_WINDOWS.md`).
2. Ejecutar `agent/releases/minidash_agent_v1_4_7.exe`.
3. En `Configuracion`: elegir `COM` y `Baudrate 115200`.
4. En `YouTube`: cargar API Key, Channel ID y Video ID.
5. `Guardar` y luego `Iniciar Auto`.

## Inicio rapido (desarrollo)
1. Instalar VS Code + PlatformIO + Python 3.10+.
2. Abrir carpeta `firmware/` y compilar:
   - `pio run`
3. Subir firmware:
   - `pio run -t upload --upload-port COM10`
4. Para agente desde fuente:
   - `cd agent/src`
   - `pip install -r requirements.txt`
   - `python agent.py`

## Protocolo serial (resumen)
Comandos principales:
- `YT;...`
- `SYS;...`
- `CLD;...`
- `THMS/THMD/THME`
- `SCR;ID=...`
- `CFG;ROT=...`
- `QRY;` / `STA;...`

Detalles completos en `docs/02_GUIA_FIRMWARE.md` y `docs/03_GUIA_AGENTE.md`.

## Publicacion segura
Antes de compartir publicamente:
- Verificar que no haya API keys/sesiones en configs
- Revisar `LICENSE_NOTES.md`

## Documentacion recomendada
- `docs/00_LEEME_Codex.md` (handoff tecnico para asistentes Codex)
- `docs/01_PRIMEROS_PASOS_WINDOWS.md` (principiantes)
- `docs/04_TROUBLESHOOTING.md` (fallas comunes)

## Estado
Version de referencia incluida:
- Agente estable: `v1_4_7`
- Firmware: base `Mini YouTube DashBoard Touch Official`
