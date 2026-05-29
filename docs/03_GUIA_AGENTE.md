# 03 - Guia Agente (detalle)

## Stack
- Python + tkinter (UI)
- pyserial (serial)
- requests (APIs)
- psutil (metricas sistema)
- Pillow (procesado miniatura)

## Archivo clave
- `agent/src/agent.py`

## Funciones principales
- Obtener datos YouTube API
- Descargar miniatura y convertir a RGB565
- Enviar bloques THM por serial
- Tomar metricas de PC y enviar `SYS`
- Consultar Claude usage y enviar `CLD`
- Leer estado de dispositivo (`QRY`/`STA`) y sincronizar UI

## Modo operativo actual
- El dispositivo define pantalla/modo real.
- El agente **lee y refleja** ese estado.
- El agente actualiza datos segun pantalla activa del dispositivo.

## Configuracion relevante
- COM (desplegable auto detectado)
- Baudrate (desplegable, default 115200)
- API key / Channel ID / Video ID
- Intervalos de refresco

## Build desde fuente
1. `cd agent/src`
2. `pip install -r requirements.txt`
3. `python agent.py`

## Build a EXE
`pyinstaller --noconfirm --clean --onefile --windowed --icon display_icon.ico --name minidash_agent_vX_Y_Z agent.py`

## Versionado recomendado
Guardar cada release en carpeta separada:
`...\Agente MiniDash\minidash_agent_vX_Y_Z\`
