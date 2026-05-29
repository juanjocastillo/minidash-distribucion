# 01 - Primeros Pasos Windows (sin experiencia)

Guia para alguien que nunca uso Arduino/PlatformIO.

## 1) Instalar software
1. Instalar **VS Code**.
2. Instalar **Python 3.10+** (activar opcion "Add Python to PATH").
3. Abrir VS Code e instalar extension **PlatformIO IDE**.
4. Reiniciar VS Code.

## 2) Abrir firmware
1. En VS Code: `File > Open Folder...`
2. Elegir carpeta `firmware` de este paquete.
3. Esperar que PlatformIO termine de indexar.

## 3) Conectar placa y subir firmware
1. Conectar **Waveshare ESP32-C6-Touch-LCD-1.47** por USB.
2. Ver puerto COM en Windows (Administrador de dispositivos).
3. En terminal de VS Code dentro de `firmware` ejecutar:
   - `pio run`
   - `pio run -t upload --upload-port COM10` (cambiar COM segun tu caso)

## 4) Usar agente (sin compilar)
1. Ir a `agent/releases`.
2. Ejecutar `minidash_agent_v1_4_7.exe`.
3. En pestaña `Configuracion` elegir COM y baudrate 115200.
4. Cargar API key + Channel ID + Video ID.
5. `Guardar` y `Iniciar Auto`.

## 5) Si queres editar el agente
1. Abrir `agent/src` en VS Code.
2. Instalar dependencias:
   - `pip install -r requirements.txt`
3. Ejecutar:
   - `python agent.py`

## 6) Compilar agente a EXE
Desde `agent/src`:
- `pyinstaller --noconfirm --clean --onefile --windowed --icon display_icon.ico --name minidash_agent_vX_Y_Z agent.py`

Guardar el EXE final en carpeta versionada de `Agente MiniDash`.
