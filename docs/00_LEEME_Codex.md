# 00 - LEEME para Codex (handoff tecnico)

Este documento esta escrito para que otro asistente Codex pueda continuar el proyecto sin contexto previo.

## Objetivo del sistema
Mostrar en una pantalla touch ESP32-C6:
- Estadisticas YouTube (canal/video)
- Miniatura del video
- Monitor de sistema de la PC (CPU/RAM/Disco/UpTime)
- Uso de Claude (sesion y semanal)

Todo alimentado por un agente de Windows que habla por puerto serial con el firmware.

## Regla de compatibilidad (muy importante)
Mantener compatibilidad con protocolo existente y con proyecto historico `Mini YouTube DashBoard V2`:
- `YT;...`
- `SYS;...`
- `CLD;...`
- `THMS/THMD/THME`
- `SCR;ID=...`
- `CFG;ROT=...`
- `QRY;` y respuesta `STA;...`

No romper nombres de campos ni semantica salvo que se migre ambos extremos en conjunto.

## Arquitectura
- Firmware: `firmware/src/main.cpp`
- Driver display: `firmware/src/Display_ST7789.*`
- Driver LVGL/touch: `firmware/src/LVGL_Driver.*`
- Agente: `agent/src/agent.py`

## Comportamiento actual del agente
- Lee estado real del dispositivo por `QRY;` + `STA;...`
- Sincroniza UI segun pantalla actual del dispositivo
- Actualiza datos segun pantalla activa del dispositivo:
  - MON: envia SYS periodicamente (default 1s)
  - YT: envia YT segun intervalo configurado
  - CLD: envia CLD segun intervalo configurado
- Selector COM y Baudrate por desplegable
- Titulo UI sin version hardcodeada

## Comportamiento touch/firmaware relevante
- Tap corto en pantalla YT: cambia modo 1/2
- Tap corto en pantalla MON: cambia animal CPU (gato/caballo/loro)
- Swipe izquierda/derecha: cambia pantalla
- ROT 180: limpia panel antes/despues de rotar para evitar fragmentos

## Flujo de trabajo recomendado para nuevos cambios
1. Cambiar en agente o firmware, no en ambos a la vez salvo necesidad.
2. Probar serial y sincronizacion `STA`.
3. Si cambia UX visible, actualizar docs.
4. Crear nueva carpeta de version de agente en:
   `...\Agente MiniDash\minidash_agent_vX_Y_Z`

## Checklist de no regresion
- Compila firmware (`pio run`)
- Sube a COM objetivo (`pio run -t upload --upload-port COMx`)
- Agente abre y detecta COM
- Touch: tap + swipe
- YT: valores y thumbnail sin corrupcion
- MON: cambio de animal sin rebote
- ROT 180: sin residuos

## Errores comunes
- COM incorrecto (subio a otro dispositivo)
- Sesion/Org de Claude vencidos
- API key YouTube invalida
- Thumbnail corrupta por orden bytes (si toca protocolo THM)

## Donde empezar si algo falla
1. `docs/04_TROUBLESHOOTING.md`
2. Ver `Estado` y `Ultimo payload` en agente
3. Confirmar `STA;...` desde serial monitor
