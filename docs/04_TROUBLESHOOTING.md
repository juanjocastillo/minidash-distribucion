# 04 - Troubleshooting

## No sube firmware
- Confirmar COM correcto.
- Probar otro cable USB de datos.
- Cerrar apps que usen el mismo puerto.
- Reintentar: `pio run -t upload --upload-port COMx`.

## Agente no conecta
- Ver COM y baudrate 115200.
- Revisar que firmware este corriendo en la placa correcta.
- Probar `QRY;` con monitor serial.

## Thumbnail rota o colores raros
- Revisar pipeline `THMS/THMD/THME`.
- Confirmar RGB565 y orden de bytes.
- Verificar init del panel y modo de color.

## Touch no responde
- Revisar mapeo touch vs rotacion.
- Confirmar que no este bloqueado por cooldown.
- Verificar driver touch AXS5106L.

## Cambio de animal vuelve atras
- Revisar sincronizacion `STA;...SRC=BTN` en agente.
- Evitar que agente reenvie `CPUV` viejo.

## Rotar 180 deja residuos
- Confirmar firmware con `LCD_ClearBlack()` antes/despues del rotate.

## Claude no muestra datos
- Verificar `Org ID` y `Session Key` vigentes.
- Session key puede cambiar al cerrar sesion o por expiracion.

## YouTube no actualiza
- Verificar API key y cuotas.
- Verificar Channel ID y Video ID.
- Probar `Comprobar Datos` en la pestaña YouTube.
