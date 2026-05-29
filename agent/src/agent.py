import configparser
import io
import sys
import threading
import time
import tkinter as tk
from datetime import datetime
from pathlib import Path
from tkinter import messagebox, ttk
try:
    import winreg
except Exception:
    winreg = None

import requests
import serial
from PIL import Image
import pystray
import psutil
from serial import SerialException
from serial.tools import list_ports

API_BASE = "https://www.googleapis.com/youtube/v3"
CLAUDE_API_BASE = "https://claude.ai/api/organizations"
CONFIG_FILENAME = "minidash_agent.conf"
THUMB_W = 172
THUMB_H_MAX = 97
CPU_DISPLAY_OPTS = ("Gato", "Caballo", "Loro", "Valores Numericos")
METRIC_DISPLAY_OPTS = ("Valores Numericos", "Barra animada")
BAUDRATE_OPTS = (9600, 19200, 38400, 57600, 74880, 115200, 230400, 460800, 921600)
STARTUP_REG_PATH = r"Software\Microsoft\Windows\CurrentVersion\Run"
STARTUP_REG_NAME = "MiniDashboardAgent"


class AgentApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("Mini Dashboard Agent")
        self.root.geometry("660x540")
        self.root.resizable(False, False)

        self.base_dir = Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent
        self.config_path = self.base_dir / CONFIG_FILENAME
        self.icon_path = self.base_dir / "display_icon.png"
        if self.icon_path.exists():
            try:
                self.root.iconphoto(True, tk.PhotoImage(file=str(self.icon_path)))
            except Exception:
                pass

        self.worker = None
        self.stop_event = threading.Event()
        self.shutdown_event = threading.Event()
        self.serial_lock = threading.Lock()
        self.tray_icon = None
        self.tray_thread = None
        self.tray_visible = False

        cfg = self.load_config()

        self.api_key = tk.StringVar(value=cfg["api_key"])
        self.channel_id = tk.StringVar(value=cfg["channel_id"])
        self.video_id = tk.StringVar(value=cfg["video_id"])
        self.interval_min = tk.IntVar(value=cfg["check_interval_min"])
        self.view_mode = tk.IntVar(value=cfg["view_mode"])
        self.mode2_switch_sec = tk.IntVar(value=cfg["mode2_switch_sec"])
        self.mode3_target = tk.StringVar(value=cfg["mode3_target"])
        self.sysmon_disk = tk.StringVar(value=cfg["sysmon_disk"])
        self.sysmon_interval_sec = tk.IntVar(value=cfg["sysmon_interval_sec"])
        self.sysmon_cpu_window_sec = tk.IntVar(value=cfg["sysmon_cpu_window_sec"])
        self.sysmon_cat_threshold = tk.IntVar(value=cfg["sysmon_cat_threshold"])
        self.sysmon_cpu_display = tk.StringVar(value=cfg["sysmon_cpu_display"])
        self.sysmon_ram_display = tk.StringVar(value=cfg["sysmon_ram_display"])
        self.sysmon_disk_display = tk.StringVar(value=cfg["sysmon_disk_display"])
        self.sysmon_up_display = tk.StringVar(value=cfg["sysmon_up_display"])
        self.sysmon_color = tk.StringVar(value=cfg["sysmon_color"])
        self.serial_port = tk.StringVar(value=cfg["serial_port"])
        self.baudrate = tk.IntVar(value=cfg["baudrate"])
        self.run_at_startup = tk.BooleanVar(value=cfg["run_at_startup"])
        self.rotate_180 = tk.BooleanVar(value=cfg["rotate_180"])
        self.claude_org_id = tk.StringVar(value=cfg["claude_org_id"])
        self.claude_session_key = tk.StringVar(value=cfg["claude_session_key"])
        self.claude_refresh_min = tk.IntVar(value=cfg["claude_refresh_min"])
        self.claude_session_view = tk.StringVar(value=cfg["claude_session_view"])
        self.claude_week_view = tk.StringVar(value=cfg["claude_week_view"])

        self.status = tk.StringVar(value="Listo")
        self.last_payload = tk.StringVar(value="Sin envio todavia")
        self.last_thumb_video_id = cfg.get("last_thumb_video_id", "")
        self.claude_cache = {"s_pct": -1, "s_min": -1, "w_pct": -1, "w_rst": ""}
        self.last_claude_fetch_monotonic = 0.0
        self.device_screen = "YT"
        self.device_mode = None
        self.device_mode3 = None
        self.device_cpu_view = None
        self.suppress_tab_event = False
        self.last_auto_thumb_force_ts = 0.0
        self.ui_lock_until = 0.0
        self.action_running = False
        self.cpu_samples = []
        psutil.cpu_percent(interval=None)
        self.normalize_sysmon_display_vars()

        self.build_ui()
        self.refresh_com_ports()
        self.root.bind("<Unmap>", self.on_minimize)
        self.state_watcher = threading.Thread(target=self.device_state_watch_loop, daemon=True)
        self.state_watcher.start()
        if self.run_at_startup.get():
            self.root.after(600, self.on_start)

    def send_screen_command(self, screen_id):
        port = self.serial_port.get().strip()
        if not port:
            return
        baud = self.baudrate.get()
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 1
            ser.write_timeout = 1
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(0.25)
                ser.write(f"SCR;ID={screen_id}\n".encode("ascii", errors="ignore"))
                ser.flush()
            finally:
                ser.close()

    def send_rotation_command(self):
        port = self.serial_port.get().strip()
        if not port:
            return
        baud = self.baudrate.get()
        rot = 1 if self.rotate_180.get() else 0
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 1
            ser.write_timeout = 1
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(0.25)
                ser.write(f"CFG;ROT={rot}\n".encode("ascii", errors="ignore"))
                ser.flush()
            finally:
                ser.close()

    def on_tab_changed(self, _event=None):
        if self.suppress_tab_event:
            return
        if not hasattr(self, "notebook"):
            return
        self.mark_local_change()
        self.status.set("Vista local del agente. La pantalla real se sincroniza desde el dispositivo.")

    def _handle_tab_change_async(self, tab_text):
        try:
            if tab_text == "YouTube":
                self.root.after(0, lambda: self.status.set("Pantalla: YouTube"))
            elif tab_text == "Monitor de Sistema":
                self.root.after(0, lambda: self.status.set("Pantalla: Monitor de Sistema"))
            elif tab_text == "Claude Usage":
                self.root.after(0, lambda: self.status.set("Pantalla: Claude Usage"))
            elif tab_text == "Configuracion":
                self.root.after(0, lambda: self.status.set("Pantalla: Configuracion"))
        except SerialException as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error serial pantalla: {e}"))

    def _send_youtube_now_safe(self):
        try:
            self.send_once(force_thumb=True)
        except Exception as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error YouTube: {e}"))

    def _send_sys_now_safe(self):
        try:
            self.send_sys_once()
        except Exception as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error SYS: {e}"))

    def _send_rotation_now_safe(self):
        try:
            self.send_rotation_command()
        except Exception as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error ROT: {e}"))

    def parse_sta_line(self, line):
        if not line.startswith("STA;"):
            return None
        out = {}
        parts = line.strip().split(";")
        for p in parts[1:]:
            if "=" in p:
                k, v = p.split("=", 1)
                out[k] = v
        return out

    def query_device_state(self):
        port = self.serial_port.get().strip()
        if not port:
            return
        baud = self.baudrate.get()
        trigger_sys_push = False
        trigger_yt_push = False
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 0.25
            ser.write_timeout = 1
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(0.2)
                ser.reset_input_buffer()
                ser.write(b"QRY;\n")
                ser.flush()
                deadline = time.time() + 1.0
                while time.time() < deadline:
                    raw = ser.readline()
                    if not raw:
                        continue
                    line = raw.decode("ascii", errors="ignore").strip()
                    st = self.parse_sta_line(line)
                    if not st:
                        continue
                    scr = st.get("SCR", self.device_screen)
                    try:
                        md = int(st.get("MODE", self.view_mode.get()))
                    except Exception:
                        md = self.view_mode.get()
                    if md == 3:
                        md = 2
                    try:
                        m3 = int(st.get("MODE3", 0))
                    except Exception:
                        m3 = 0
                    cpuv = st.get("CPUV", "")
                    cpu_map = {
                        "CAT": "Gato",
                        "HORSE": "Caballo",
                        "PARROT": "Loro",
                        "NUM": "Valores Numericos",
                    }
                    prev_screen = self.device_screen
                    prev_mode = self.device_mode
                    prev_mode3 = self.device_mode3
                    self.device_screen = scr
                    self.device_mode = md
                    self.device_mode3 = m3
                    self.device_cpu_view = cpu_map.get(cpuv, None)
                    src = st.get("SRC", "")
                    if src == "BTN":
                        self.root.after(0, self.apply_device_runtime_state_from_btn)
                    if src == "BTN" and time.monotonic() >= self.ui_lock_until:
                        self.root.after(0, self.apply_device_state_to_ui)
                    if src == "BTN" and scr == "MON" and prev_screen != "MON":
                        trigger_sys_push = True
                    if (
                        src == "BTN"
                        and scr == "YT"
                        and md == 2
                        and m3 == 1
                        and (prev_screen != "YT" or prev_mode != 2 or prev_mode3 != 1)
                    ):
                        trigger_yt_push = True
                    return
            finally:
                ser.close()
                if trigger_sys_push:
                    threading.Thread(target=self._send_sys_now_safe, daemon=True).start()
                if trigger_yt_push:
                    threading.Thread(target=self._send_youtube_now_safe, daemon=True).start()

    def apply_device_runtime_state_from_btn(self):
        # Keep runtime UI vars aligned with device button/touch changes so
        # background SYS pushes do not overwrite the new on-device state.
        if self.device_cpu_view in CPU_DISPLAY_OPTS:
            self.sysmon_cpu_display.set(self.device_cpu_view)
        if self.device_mode in (1, 2):
            self.view_mode.set(self.device_mode)

    def apply_device_state_to_ui(self):
        if self.device_mode in (1, 2):
            self.view_mode.set(self.device_mode)
        if self.device_mode3 in (0, 1):
            self.mode3_target.set("video")
        if self.device_cpu_view in CPU_DISPLAY_OPTS:
            self.sysmon_cpu_display.set(self.device_cpu_view)
        if hasattr(self, "notebook"):
            self.suppress_tab_event = True
            if self.device_screen == "MON":
                self.notebook.select(1)
            elif self.device_screen == "CLD":
                self.notebook.select(2)
            elif self.device_screen == "YT":
                self.notebook.select(0)
            self.suppress_tab_event = False

    def create_tray_image(self):
        try:
            return Image.open(self.icon_path).convert("RGBA")
        except Exception:
            # fallback tiny image
            img = Image.new("RGBA", (64, 64), (40, 50, 70, 255))
            return img

    def show_tray(self):
        if self.tray_visible:
            return
        img = self.create_tray_image()
        menu = pystray.Menu(
            pystray.MenuItem("Restaurar", self.on_tray_restore),
            pystray.MenuItem("Salir", self.on_tray_exit),
        )
        self.tray_icon = pystray.Icon("minidash_agent", img, "Mini Dashboard Agent", menu)
        self.tray_thread = threading.Thread(target=self.tray_icon.run, daemon=True)
        self.tray_thread.start()
        self.tray_visible = True

    def hide_tray(self):
        if self.tray_icon:
            try:
                self.tray_icon.stop()
            except Exception:
                pass
        self.tray_icon = None
        self.tray_visible = False

    def on_minimize(self, _event=None):
        if self.root.state() == "iconic":
            self.root.withdraw()
            self.show_tray()

    def on_tray_restore(self, _icon=None, _item=None):
        self.root.after(0, self.restore_from_tray)

    def restore_from_tray(self):
        self.hide_tray()
        self.root.deiconify()
        self.root.state("normal")
        self.root.lift()
        self.root.focus_force()

    def on_tray_exit(self, _icon=None, _item=None):
        self.root.after(0, self.exit_app)

    def exit_app(self):
        self.shutdown_event.set()
        self.on_stop()
        self.hide_tray()
        self.root.destroy()

    def device_state_watch_loop(self):
        next_sys_push = 0.0
        next_yt_push = 0.0
        next_cld_push = 0.0
        while not self.shutdown_event.is_set():
            try:
                self.query_device_state()
            except (SerialException, OSError):
                pass
            now = time.monotonic()
            if self.device_screen == "MON" and now >= next_sys_push:
                try:
                    self.send_sys_once()
                except (SerialException, OSError, ValueError):
                    pass
                next_sys_push = now + max(1, self.sysmon_interval_sec.get())
            if self.device_screen == "YT" and now >= next_yt_push:
                try:
                    force_thumb = (self.device_mode == 2 and self.device_mode3 == 1)
                    self.send_once(force_thumb=force_thumb)
                except (requests.RequestException, RuntimeError, SerialException, ValueError, OSError):
                    pass
                next_yt_push = now + max(5, self.interval_min.get() * 60)
            if self.device_screen == "CLD" and now >= next_cld_push:
                try:
                    if self.claude_org_id.get().strip() and self.claude_session_key.get().strip():
                        self.send_claude_once(force=False)
                except (requests.RequestException, RuntimeError, SerialException, ValueError, OSError):
                    pass
                next_cld_push = now + max(300, self.claude_refresh_min.get() * 60)
            if self.device_screen != "MON":
                next_sys_push = now + 0.2
            if self.device_screen != "YT":
                next_yt_push = now + 0.2
            if self.device_screen != "CLD":
                next_cld_push = now + 0.2
            time.sleep(0.5)

    def load_config(self):
        default = {
            "api_key": "",
            "channel_id": "",
            "video_id": "",
            "check_interval_min": 5,
            "view_mode": 1,
            "mode2_switch_sec": 10,
            "mode3_target": "video",
            "sysmon_disk": "C:\\",
            "sysmon_interval_sec": 1,
            "sysmon_cpu_window_sec": 3,
            "sysmon_cat_threshold": 2,
            "sysmon_cpu_display": "cat",
            "sysmon_ram_display": "numeric",
            "sysmon_disk_display": "numeric",
            "sysmon_up_display": "numeric",
            "sysmon_color": "#FFFFFF",
            "serial_port": "COM5",
            "baudrate": 115200,
            "run_at_startup": False,
            "rotate_180": False,
            "last_thumb_video_id": "",
            "claude_org_id": "",
            "claude_session_key": "",
            "claude_refresh_min": 5,
            "claude_session_view": "bar",
            "claude_week_view": "bar",
        }

        parser = configparser.ConfigParser()
        if self.config_path.exists():
            try:
                parser.read(self.config_path, encoding="utf-8")
                default["api_key"] = parser.get("youtube", "api_key", fallback=default["api_key"])
                default["channel_id"] = parser.get("youtube", "channel_id", fallback=default["channel_id"])
                default["video_id"] = parser.get("youtube", "video_id", fallback=default["video_id"])
                default["check_interval_min"] = parser.getint("app", "check_interval_min", fallback=default["check_interval_min"])
                default["view_mode"] = parser.getint("app", "view_mode", fallback=default["view_mode"])
                default["mode2_switch_sec"] = parser.getint("app", "mode2_switch_sec", fallback=default["mode2_switch_sec"])
                default["mode3_target"] = "video"
                default["sysmon_disk"] = parser.get("sysmon", "disk", fallback=default["sysmon_disk"])
                default["sysmon_interval_sec"] = parser.getint("sysmon", "interval_sec", fallback=default["sysmon_interval_sec"])
                default["sysmon_cpu_window_sec"] = parser.getint("sysmon", "cpu_window_sec", fallback=default["sysmon_cpu_window_sec"])
                default["sysmon_cat_threshold"] = parser.getint("sysmon", "cat_threshold", fallback=default["sysmon_cat_threshold"])
                default["sysmon_cpu_display"] = parser.get("sysmon", "cpu_display", fallback=default["sysmon_cpu_display"])
                default["sysmon_ram_display"] = parser.get("sysmon", "ram_display", fallback=default["sysmon_ram_display"])
                default["sysmon_disk_display"] = parser.get("sysmon", "disk_display", fallback=default["sysmon_disk_display"])
                default["sysmon_up_display"] = parser.get("sysmon", "up_display", fallback=default["sysmon_up_display"])
                default["sysmon_color"] = parser.get("sysmon", "color", fallback=default["sysmon_color"])
                default["serial_port"] = parser.get("serial", "port", fallback=default["serial_port"])
                default["baudrate"] = parser.getint("serial", "baudrate", fallback=default["baudrate"])
                default["run_at_startup"] = parser.getboolean("app", "run_at_startup", fallback=default["run_at_startup"])
                default["rotate_180"] = parser.getboolean("app", "rotate_180", fallback=default["rotate_180"])
                default["last_thumb_video_id"] = parser.get("cache", "last_thumb_video_id", fallback=default["last_thumb_video_id"])
                default["claude_org_id"] = parser.get("claude", "org_id", fallback=default["claude_org_id"])
                default["claude_session_key"] = parser.get("claude", "session_key", fallback=default["claude_session_key"])
                default["claude_refresh_min"] = parser.getint("claude", "refresh_min", fallback=default["claude_refresh_min"])
                default["claude_session_view"] = parser.get("claude", "session_view", fallback=default["claude_session_view"])
                default["claude_week_view"] = parser.get("claude", "week_view", fallback=default["claude_week_view"])
            except Exception:
                pass
        return default

    def save_config(self):
        parser = configparser.ConfigParser()
        parser["youtube"] = {
            "api_key": self.api_key.get().strip(),
            "channel_id": self.channel_id.get().strip(),
            "video_id": self.video_id.get().strip(),
        }
        parser["app"] = {
            "check_interval_min": str(self.interval_min.get()),
            "view_mode": str(self.view_mode.get()),
            "mode2_switch_sec": str(self.mode2_switch_sec.get()),
            "mode3_target": "video",
            "run_at_startup": "true" if self.run_at_startup.get() else "false",
            "rotate_180": "true" if self.rotate_180.get() else "false",
        }
        parser["sysmon"] = {
            "enabled": "true",
            "disk": self.sysmon_disk.get().strip(),
            "interval_sec": str(self.sysmon_interval_sec.get()),
            "cpu_window_sec": str(self.sysmon_cpu_window_sec.get()),
            "cat_threshold": str(self.sysmon_cat_threshold.get()),
            "cpu_display": self.sysmon_cpu_display.get(),
            "ram_display": self.sysmon_ram_display.get(),
            "disk_display": self.sysmon_disk_display.get(),
            "up_display": self.sysmon_up_display.get(),
            "color": self.sysmon_color.get().strip().upper(),
        }
        parser["serial"] = {
            "port": self.serial_port.get().strip(),
            "baudrate": str(self.baudrate.get()),
        }
        parser["cache"] = {"last_thumb_video_id": self.last_thumb_video_id}
        parser["claude"] = {
            "org_id": self.claude_org_id.get().strip(),
            "session_key": self.claude_session_key.get().strip(),
            "refresh_min": str(self.claude_refresh_min.get()),
            "session_view": self.claude_session_view.get().strip().lower(),
            "week_view": self.claude_week_view.get().strip().lower(),
        }
        with self.config_path.open("w", encoding="utf-8") as f:
            parser.write(f)

    def build_ui(self):
        style = ttk.Style()
        style.theme_use("clam")

        frame = ttk.Frame(self.root, padding=14)
        frame.pack(fill="both", expand=True)

        ttk.Label(frame, text="Mini Dashboard Agent", font=("Segoe UI", 14, "bold")).grid(row=0, column=0, columnspan=3, sticky="w", pady=(0, 10))

        notebook = ttk.Notebook(frame)
        notebook.grid(row=1, column=0, columnspan=3, sticky="nsew")
        self.notebook = notebook

        tab_youtube = ttk.Frame(notebook, padding=10)
        tab_sysmon = ttk.Frame(notebook, padding=10)
        tab_claude = ttk.Frame(notebook, padding=10)
        tab_serial = ttk.Frame(notebook, padding=10)
        notebook.add(tab_youtube, text="YouTube")
        notebook.add(tab_sysmon, text="Monitor de Sistema")
        notebook.add(tab_claude, text="Claude Usage")
        notebook.add(tab_serial, text="Configuracion")
        notebook.bind("<<NotebookTabChanged>>", self.on_tab_changed)

        self.add_entry(tab_youtube, "YouTube API Key", self.api_key, 0)
        self.add_entry(tab_youtube, "Channel ID", self.channel_id, 1)
        self.add_entry(tab_youtube, "Video ID", self.video_id, 2)
        for c in range(3):
            tab_youtube.columnconfigure(c, weight=1)

        ttk.Label(tab_youtube, text="Frecuencia de chequeo (min)").grid(row=3, column=0, sticky="w", pady=5)
        interval_combo = ttk.Combobox(tab_youtube, textvariable=self.interval_min, state="readonly", width=12)
        interval_combo["values"] = list(range(5, 61, 5))
        interval_combo.grid(row=3, column=1, sticky="w", pady=5)

        ttk.Label(tab_youtube, text="Modo de visualizacion por defecto").grid(row=4, column=0, sticky="w", pady=5)
        mode_combo = ttk.Combobox(tab_youtube, textvariable=self.view_mode, state="readonly", width=12)
        mode_combo["values"] = [1, 2]
        mode_combo.grid(row=4, column=1, sticky="w", pady=5)
        mode_combo.bind("<<ComboboxSelected>>", lambda _e: self.mark_local_change())

        ttk.Label(tab_sysmon, text="Unidad Disco (Windows)").grid(row=0, column=0, sticky="w", pady=5)
        ttk.Entry(tab_sysmon, textvariable=self.sysmon_disk, width=14).grid(row=0, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="Frecuencia envio (seg)").grid(row=1, column=0, sticky="w", pady=5)
        ttk.Spinbox(tab_sysmon, from_=1, to=60, textvariable=self.sysmon_interval_sec, width=10).grid(row=1, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="Ventana CPU (seg)").grid(row=2, column=0, sticky="w", pady=5)
        ttk.Spinbox(tab_sysmon, from_=1, to=30, textvariable=self.sysmon_cpu_window_sec, width=10).grid(row=2, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="Umbral gato (%)").grid(row=3, column=0, sticky="w", pady=5)
        ttk.Spinbox(tab_sysmon, from_=1, to=20, textvariable=self.sysmon_cat_threshold, width=10).grid(row=3, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="CPU").grid(row=4, column=0, sticky="w", pady=5)
        cpu_disp = ttk.Combobox(tab_sysmon, textvariable=self.sysmon_cpu_display, state="readonly", width=24)
        cpu_disp["values"] = list(CPU_DISPLAY_OPTS)
        cpu_disp.grid(row=4, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="RAM").grid(row=5, column=0, sticky="w", pady=5)
        ram_disp = ttk.Combobox(tab_sysmon, textvariable=self.sysmon_ram_display, state="readonly", width=24)
        ram_disp["values"] = list(METRIC_DISPLAY_OPTS)
        ram_disp.grid(row=5, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="Disco").grid(row=6, column=0, sticky="w", pady=5)
        disk_disp = ttk.Combobox(tab_sysmon, textvariable=self.sysmon_disk_display, state="readonly", width=24)
        disk_disp["values"] = list(METRIC_DISPLAY_OPTS)
        disk_disp.grid(row=6, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="UpTime").grid(row=7, column=0, sticky="w", pady=5)
        up_disp = ttk.Combobox(tab_sysmon, textvariable=self.sysmon_up_display, state="readonly", width=24)
        up_disp["values"] = list(METRIC_DISPLAY_OPTS)
        up_disp.grid(row=7, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="Color (hex)").grid(row=8, column=0, sticky="w", pady=5)
        ttk.Entry(tab_sysmon, textvariable=self.sysmon_color, width=14).grid(row=8, column=1, sticky="w", pady=5)
        ttk.Label(tab_sysmon, text="(Se activa al seleccionar esta pestaña)").grid(row=9, column=0, columnspan=2, sticky="w", pady=(10, 0))
        tab_sysmon.columnconfigure(0, weight=1)
        tab_sysmon.columnconfigure(1, weight=1)

        self.add_entry(tab_claude, "Claude Org ID", self.claude_org_id, 0)
        self.add_entry(tab_claude, "Session Key", self.claude_session_key, 1)
        ttk.Label(tab_claude, text="Refresh Claude (min)").grid(row=2, column=0, sticky="w", pady=5)
        claude_combo = ttk.Combobox(tab_claude, textvariable=self.claude_refresh_min, state="readonly", width=12)
        claude_combo["values"] = list(range(5, 61, 5))
        claude_combo.grid(row=2, column=1, sticky="w", pady=5)
        ttk.Label(tab_claude, text="Sesion %").grid(row=3, column=0, sticky="w", pady=5)
        sv = ttk.Combobox(tab_claude, textvariable=self.claude_session_view, state="readonly", width=14)
        sv["values"] = ["bar", "num"]
        sv.grid(row=3, column=1, sticky="w", pady=5)
        ttk.Label(tab_claude, text="Semanal %").grid(row=4, column=0, sticky="w", pady=5)
        wv = ttk.Combobox(tab_claude, textvariable=self.claude_week_view, state="readonly", width=14)
        wv["values"] = ["bar", "num"]
        wv.grid(row=4, column=1, sticky="w", pady=5)
        ttk.Button(tab_claude, text="Ayuda", command=self.show_claude_help).grid(row=5, column=0, sticky="w", pady=(10, 0))
        ttk.Button(tab_claude, text="Abrir Claude Usage", command=lambda: __import__('webbrowser').open('https://claude.ai/settings/usage')).grid(row=5, column=1, sticky="w", pady=(10, 0))
        ttk.Label(tab_claude, text="(usa endpoint /api/organizations/{org_id}/usage)").grid(row=6, column=0, columnspan=2, sticky="w", pady=(8, 0))
        for c in range(3):
            tab_claude.columnconfigure(c, weight=1)

        ttk.Label(tab_serial, text="Serial Port").grid(row=0, column=0, sticky="w", pady=5)
        self.serial_port_combo = ttk.Combobox(tab_serial, textvariable=self.serial_port, state="readonly", width=20)
        self.serial_port_combo.grid(row=0, column=1, sticky="w", pady=5)
        ttk.Button(tab_serial, text="Actualizar", command=self.refresh_com_ports).grid(row=0, column=2, sticky="w", padx=(6, 0), pady=5)

        ttk.Label(tab_serial, text="Baudrate").grid(row=1, column=0, sticky="w", pady=5)
        self.baudrate_combo = ttk.Combobox(tab_serial, textvariable=self.baudrate, state="readonly", width=20)
        self.baudrate_combo["values"] = list(BAUDRATE_OPTS)
        self.baudrate_combo.grid(row=1, column=1, sticky="w", pady=5)
        if self.baudrate.get() not in BAUDRATE_OPTS:
            self.baudrate.set(115200)
        ttk.Checkbutton(tab_serial, text="Ejecutar al inicio", variable=self.run_at_startup).grid(row=2, column=0, columnspan=2, sticky="w", pady=8)
        ttk.Checkbutton(tab_serial, text="Rotar 180°", variable=self.rotate_180).grid(row=3, column=0, columnspan=2, sticky="w", pady=4)
        for c in range(3):
            tab_serial.columnconfigure(c, weight=1)

        buttons = ttk.Frame(frame)
        buttons.grid(row=2, column=0, columnspan=3, sticky="w", pady=(12, 8))

        ttk.Button(buttons, text="Guardar", command=self.on_save).pack(side="left", padx=(0, 8))
        self.btn_check = ttk.Button(buttons, text="Comprobar Datos", command=self.on_check)
        self.btn_check.pack(side="left", padx=(0, 8))
        self.btn_send = ttk.Button(buttons, text="Guardar y Enviar", command=self.on_save_and_send)
        self.btn_send.pack(side="left", padx=(0, 8))
        ttk.Button(buttons, text="Iniciar Auto", command=self.on_start).pack(side="left", padx=(0, 8))
        ttk.Button(buttons, text="Detener", command=self.on_stop).pack(side="left")

        ttk.Label(frame, text=f"Config: {self.config_path}").grid(row=3, column=0, columnspan=3, sticky="w", pady=(6, 0))
        ttk.Label(frame, text="Estado").grid(row=4, column=0, sticky="w", pady=(10, 0))
        ttk.Label(frame, textvariable=self.status, foreground="#B00020").grid(row=5, column=0, columnspan=3, sticky="w")

        ttk.Label(frame, text="Ultimo payload").grid(row=6, column=0, sticky="w", pady=(10, 0))
        ttk.Label(frame, textvariable=self.last_payload, wraplength=620).grid(row=7, column=0, columnspan=3, sticky="w")

        for col in range(3):
            frame.columnconfigure(col, weight=1)
        frame.rowconfigure(1, weight=1)

    def add_entry(self, parent, label, variable, row):
        ttk.Label(parent, text=label).grid(row=row, column=0, sticky="w", pady=5)
        ttk.Entry(parent, textvariable=variable, width=58).grid(row=row, column=1, columnspan=2, sticky="we", pady=5)

    def refresh_com_ports(self):
        ports = sorted([p.device for p in list_ports.comports()])
        if hasattr(self, "serial_port_combo"):
            self.serial_port_combo["values"] = ports
        current = self.serial_port.get().strip()
        if current and current in ports:
            self.serial_port.set(current)
        elif ports:
            self.serial_port.set(ports[0])

    def show_claude_help(self):
        msg = (
            "1) Abri https://claude.ai/settings/usage y logueate.\n"
            "2) F12 -> Network -> Fetch/XHR -> recarga.\n"
            "3) Busca /api/organizations/{org_id}/usage y copia org_id.\n"
            "4) F12 -> Application -> Cookies -> https://claude.ai.\n"
            "5) Copia el valor de sessionKey en Session Key.\n"
            "6) Guarda y envia."
        )
        messagebox.showinfo("Ayuda Claude Usage", msg)

    def on_save(self):
        try:
            self.validate_inputs()
            self.save_config()
            self.apply_startup_setting()
            self.status.set("Configuracion guardada")
        except ValueError as exc:
            messagebox.showerror("Error", str(exc))
            return
        # Save is global config-only by design.

    def on_save_and_send(self):
        tab_text = self.notebook.tab(self.notebook.select(), "text") if hasattr(self, "notebook") else "YouTube"
        try:
            self.validate_inputs_for_tab(tab_text)
            self.save_config()
            self.apply_startup_setting()
        except ValueError as exc:
            messagebox.showerror("Error", str(exc))
            return
        self.start_action(f"Enviando {tab_text}...", lambda: self._save_and_send_worker(tab_text))

    def apply_startup_setting(self):
        if winreg is None:
            return
        target = Path(sys.executable).resolve() if getattr(sys, "frozen", False) else Path(__file__).resolve()
        cmd = f"\"{target}\""
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, STARTUP_REG_PATH, 0, winreg.KEY_SET_VALUE) as key:
            if self.run_at_startup.get():
                winreg.SetValueEx(key, STARTUP_REG_NAME, 0, winreg.REG_SZ, cmd)
            else:
                try:
                    winreg.DeleteValue(key, STARTUP_REG_NAME)
                except FileNotFoundError:
                    pass

    def on_check(self):
        tab_text = self.notebook.tab(self.notebook.select(), "text") if hasattr(self, "notebook") else "YouTube"
        try:
            self.validate_inputs_for_tab(tab_text)
        except ValueError as exc:
            self.status.set(f"Error en comprobacion: {exc}")
            return
        self.start_action(f"Comprobando {tab_text}...", lambda: self._check_worker(tab_text))

    def _save_and_send_worker(self, tab_text):
        try:
            self.mark_local_change()
            # Only send from this action, and only for current tab.
            if tab_text == "YouTube":
                self.send_rotation_command()
                self.send_screen_command("YT")
                self.send_once(force_thumb=True)
            elif tab_text == "Monitor de Sistema":
                self.send_rotation_command()
                self.send_screen_command("MON")
                self.send_sys_once()
            elif tab_text == "Claude Usage":
                self.send_rotation_command()
                self.send_screen_command("CLD")
                self.send_claude_once(force=True)
            elif tab_text == "Configuracion":
                self.send_rotation_command()
            self.root.after(0, lambda: self.status.set(f"Envio OK ({tab_text})"))
        except (requests.RequestException, RuntimeError, SerialException, ValueError) as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error: {e}"))
        finally:
            self.root.after(0, self.finish_action)

    def _check_worker(self, tab_text):
        try:
            if tab_text == "YouTube":
                chv, chs = self.fetch_channel_stats()
                vdv, vdl, vdc, thumb_url = self.fetch_video_stats()
                self.download_thumb_rgb565(thumb_url)
                summary = f"OK YouTube | Canal V:{chv} S:{chs} | Video V:{vdv} L:{vdl} C:{vdc} | THM:ok"
                self.root.after(0, lambda s=summary: self.status.set(s))
            elif tab_text == "Monitor de Sistema":
                payload = self.build_sys_payload()
                self.root.after(0, lambda p=payload: self.last_payload.set(p))
                self.root.after(0, lambda: self.status.set("OK Monitor de Sistema"))
            elif tab_text == "Claude Usage":
                if self.claude_org_id.get().strip() and self.claude_session_key.get().strip():
                    cld = self.fetch_claude_usage()
                    self.claude_cache = cld
                    self.last_claude_fetch_monotonic = time.monotonic()
                    self.root.after(0, lambda: self.status.set(f"OK Claude | S:{cld['s_pct']}% W:{cld['w_pct']}%"))
                else:
                    self.root.after(0, lambda: self.status.set("Claude: faltan Org ID o Session Key"))
            else:
                self.root.after(0, lambda: self.status.set("OK Configuracion"))
        except (ValueError, requests.RequestException, RuntimeError, SerialException) as exc:
            self.root.after(0, lambda e=str(exc): self.status.set(f"Error en comprobacion: {e}"))
        finally:
            self.root.after(0, self.finish_action)

    def start_action(self, status_text, target_fn):
        if self.action_running:
            self.status.set("Espera: accion en curso")
            return
        self.action_running = True
        self.btn_check.config(state="disabled")
        self.btn_send.config(state="disabled")
        self.status.set(status_text)
        threading.Thread(target=target_fn, daemon=True).start()

    def finish_action(self):
        self.action_running = False
        self.btn_check.config(state="normal")
        self.btn_send.config(state="normal")

    def on_start(self):
        if self.worker and self.worker.is_alive():
            self.status.set("Ya esta ejecutando")
            return
        try:
            self.validate_inputs()
            self.save_config()
        except ValueError as exc:
            messagebox.showerror("Error", str(exc))
            return

        self.stop_event.clear()
        self.worker = threading.Thread(target=self.run_loop, daemon=True)
        self.worker.start()
        self.status.set("Auto lectura corriendo")

    def on_stop(self):
        self.stop_event.set()
        self.status.set("Auto lectura detenida")

    def validate_inputs_for_tab(self, tab_text):
        if tab_text == "YouTube":
            if not self.api_key.get().strip():
                raise ValueError("Falta API key")
            if not self.channel_id.get().strip():
                raise ValueError("Falta Channel ID")
            if not self.video_id.get().strip():
                raise ValueError("Falta Video ID")
            if self.interval_min.get() < 5 or self.interval_min.get() > 60 or self.interval_min.get() % 5 != 0:
                raise ValueError("Frecuencia invalida. Debe ser 5,10,15...60 minutos")
            if self.view_mode.get() not in (1, 2):
                raise ValueError("Modo invalido")
            return
        if tab_text == "Monitor de Sistema":
            if not self.sysmon_disk.get().strip():
                raise ValueError("Falta unidad de disco para Monitor de Sistema")
            if self.sysmon_interval_sec.get() < 1 or self.sysmon_interval_sec.get() > 60:
                raise ValueError("Frecuencia de Monitor de Sistema invalida (1..60)")
            if self.sysmon_cpu_window_sec.get() < 1 or self.sysmon_cpu_window_sec.get() > 30:
                raise ValueError("Ventana CPU invalida (1..30)")
            if self.sysmon_cat_threshold.get() < 1 or self.sysmon_cat_threshold.get() > 20:
                raise ValueError("Umbral gato invalido (1..20)")
            self.normalize_sysmon_display_vars()
            if self.sysmon_cpu_display.get() not in CPU_DISPLAY_OPTS:
                raise ValueError("Visualizacion CPU invalida")
            if self.sysmon_ram_display.get() not in METRIC_DISPLAY_OPTS:
                raise ValueError("Visualizacion RAM invalida")
            if self.sysmon_disk_display.get() not in METRIC_DISPLAY_OPTS:
                raise ValueError("Visualizacion Disco invalida")
            if self.sysmon_up_display.get() not in METRIC_DISPLAY_OPTS:
                raise ValueError("Visualizacion UpTime invalida")
            color = self.sysmon_color.get().strip().upper()
            if len(color) != 7 or not color.startswith("#"):
                raise ValueError("Color invalido. Use formato #RRGGBB")
            try:
                int(color[1:], 16)
            except ValueError as exc:
                raise ValueError("Color invalido. Use formato #RRGGBB") from exc
            return
        if tab_text == "Claude Usage":
            if self.claude_refresh_min.get() < 1 or self.claude_refresh_min.get() > 60:
                raise ValueError("Frecuencia Claude invalida (1..60)")
            return
        if tab_text == "Configuracion":
            if not self.serial_port.get().strip():
                raise ValueError("Falta puerto serial")
            if self.baudrate.get() <= 0:
                raise ValueError("Baudrate invalido")
            return

    def validate_inputs(self):
        if not self.api_key.get().strip():
            raise ValueError("Falta API key")
        if not self.channel_id.get().strip():
            raise ValueError("Falta Channel ID")
        if not self.video_id.get().strip():
            raise ValueError("Falta Video ID")
        if self.interval_min.get() < 5 or self.interval_min.get() > 60 or self.interval_min.get() % 5 != 0:
            raise ValueError("Frecuencia invalida. Debe ser 5,10,15...60 minutos")
        if self.view_mode.get() not in (1, 2):
            raise ValueError("Modo invalido")
        if not self.sysmon_disk.get().strip():
            raise ValueError("Falta unidad de disco para Monitor de Sistema")
        if self.sysmon_interval_sec.get() < 1 or self.sysmon_interval_sec.get() > 60:
            raise ValueError("Frecuencia de Monitor de Sistema invalida (1..60)")
        if self.sysmon_cpu_window_sec.get() < 1 or self.sysmon_cpu_window_sec.get() > 30:
            raise ValueError("Ventana CPU invalida (1..30)")
        if self.sysmon_cat_threshold.get() < 1 or self.sysmon_cat_threshold.get() > 20:
            raise ValueError("Umbral gato invalido (1..20)")
        self.normalize_sysmon_display_vars()
        if self.sysmon_cpu_display.get() not in CPU_DISPLAY_OPTS:
            raise ValueError("Visualizacion CPU invalida")
        if self.sysmon_ram_display.get() not in METRIC_DISPLAY_OPTS:
            raise ValueError("Visualizacion RAM invalida")
        if self.sysmon_disk_display.get() not in METRIC_DISPLAY_OPTS:
            raise ValueError("Visualizacion Disco invalida")
        if self.sysmon_up_display.get() not in METRIC_DISPLAY_OPTS:
            raise ValueError("Visualizacion UpTime invalida")
        color = self.sysmon_color.get().strip().upper()
        if len(color) != 7 or not color.startswith("#"):
            raise ValueError("Color invalido. Use formato #RRGGBB")
        try:
            int(color[1:], 16)
        except ValueError as exc:
            raise ValueError("Color invalido. Use formato #RRGGBB") from exc
        if self.claude_refresh_min.get() < 5 or self.claude_refresh_min.get() > 60 or self.claude_refresh_min.get() % 5 != 0:
            raise ValueError("Refresh Claude invalido. Debe ser 5,10,15...60 minutos")
        if self.claude_session_view.get().strip().lower() not in ("bar", "num"):
            raise ValueError("Sesion % de Claude invalido (bar o num)")
        if self.claude_week_view.get().strip().lower() not in ("bar", "num"):
            raise ValueError("Semanal % de Claude invalido (bar o num)")

    def fetch_channel_stats(self):
        params = {
            "part": "statistics",
            "id": self.channel_id.get().strip(),
            "key": self.api_key.get().strip(),
        }
        resp = requests.get(f"{API_BASE}/channels", params=params, timeout=20)
        if resp.status_code != 200:
            try:
                err = resp.json().get("error", {}).get("message", resp.text)
            except Exception:
                err = resp.text
            raise RuntimeError(f"Error YouTube channels: {err}")
        data = resp.json().get("items", [])
        if not data:
            raise RuntimeError("Channel ID no encontrado")
        st = data[0].get("statistics", {})
        return int(st.get("viewCount", 0)), int(st.get("subscriberCount", 0))

    def fetch_video_stats(self):
        params = {
            "part": "statistics,snippet",
            "id": self.video_id.get().strip(),
            "key": self.api_key.get().strip(),
        }
        resp = requests.get(f"{API_BASE}/videos", params=params, timeout=20)
        if resp.status_code != 200:
            try:
                err = resp.json().get("error", {}).get("message", resp.text)
            except Exception:
                err = resp.text
            raise RuntimeError(f"Error YouTube videos: {err}")
        data = resp.json().get("items", [])
        if not data:
            raise RuntimeError("Video ID no encontrado")
        item = data[0]
        st = item.get("statistics", {})
        snippet = item.get("snippet", {})
        thumbs = snippet.get("thumbnails", {})
        thumb_url = (
            thumbs.get("high", {}).get("url")
            or thumbs.get("medium", {}).get("url")
            or thumbs.get("default", {}).get("url")
            or ""
        )
        return int(st.get("viewCount", 0)), int(st.get("likeCount", 0)), int(st.get("commentCount", 0)), thumb_url

    def fetch_claude_usage(self):
        org_id = self.claude_org_id.get().strip()
        sk = self.claude_session_key.get().strip()
        if not org_id or not sk:
            raise ValueError("Completa Claude Org ID y Session Key")
        url = f"{CLAUDE_API_BASE}/{org_id}/usage"
        cookies = {"sessionKey": sk, "lastActiveOrg": org_id}
        headers = {"Accept": "application/json", "User-Agent": "MiniDashboardAgent/1.3"}
        resp = requests.get(url, cookies=cookies, headers=headers, timeout=20)
        if resp.status_code != 200:
            raise RuntimeError(f"Claude HTTP {resp.status_code}: {resp.text[:120]}")
        data = resp.json()
        five = data.get("five_hour") or {}
        seven = data.get("seven_day") or {}
        s_pct = int(round(float(five.get("utilization", -1)))) if five.get("utilization") is not None else -1
        w_pct = int(round(float(seven.get("utilization", -1)))) if seven.get("utilization") is not None else -1
        s_rst = five.get("resets_at")
        w_rst = seven.get("resets_at")
        s_min = -1
        if s_rst:
            try:
                dt = datetime.fromisoformat(str(s_rst).replace("Z", "+00:00"))
                mins = int((dt.timestamp() - time.time()) / 60)
                s_min = mins if mins >= 0 else -1
            except Exception:
                s_min = -1
        w_rst_str = ""
        if w_rst:
            try:
                dt = datetime.fromisoformat(str(w_rst).replace("Z", "+00:00")).astimezone()
                dias = ["lun", "mar", "mie", "jue", "vie", "sab", "dom"]
                w_rst_str = f"{dias[dt.weekday()]} {dt.day:02d} {dt.hour:02d}:{dt.minute:02d}"
            except Exception:
                w_rst_str = str(w_rst)
        return {"s_pct": s_pct, "s_min": s_min, "w_pct": w_pct, "w_rst": w_rst_str}

    def build_claude_payload(self, cld):
        wr = (cld.get("w_rst") or "").replace(";", ",").replace("\n", " ").replace("\r", " ")
        spv = "BAR" if self.claude_session_view.get().strip().lower() == "bar" else "NUM"
        wpv = "BAR" if self.claude_week_view.get().strip().lower() == "bar" else "NUM"
        return f"CLD;SP={cld.get('s_pct',-1)};SM={cld.get('s_min',-1)};WP={cld.get('w_pct',-1)};WR={wr};SPV={spv};WPV={wpv}\n"

    def send_claude_once(self, force=False):
        now = time.monotonic()
        refresh_sec = max(300, self.claude_refresh_min.get() * 60)
        if force or (now - self.last_claude_fetch_monotonic) >= refresh_sec:
            self.claude_cache = self.fetch_claude_usage()
            self.last_claude_fetch_monotonic = now
        payload = self.build_claude_payload(self.claude_cache)
        self.send_payload(payload)
        self.last_payload.set(payload.strip())

    def build_payload(self, chv, chs, vdv, vdl, vdc):
        mode = self.view_mode.get()
        mode3 = 1
        sw = 0
        return f"YT;CHV={chv};CHS={chs};VDV={vdv};VDL={vdl};VDC={vdc};MODE={mode};MODE3={mode3};SW={sw}\n"

    def mark_local_change(self):
        self.ui_lock_until = time.monotonic() + 2.0

    def send_payload(self, payload):
        port = self.serial_port.get().strip()
        baud = self.baudrate.get()
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 2
            ser.write_timeout = 2
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(1.2)
                ser.reset_input_buffer()
                ser.write(payload.encode("ascii", errors="ignore"))
                ser.flush()
                time.sleep(0.2)
                ser.write(payload.encode("ascii", errors="ignore"))
                ser.flush()
            finally:
                ser.close()

    def send_sys_line(self, line):
        port = self.serial_port.get().strip()
        baud = self.baudrate.get()
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 2
            ser.write_timeout = 2
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(0.35)
                ser.write((line.rstrip("\n") + "\n").encode("ascii", errors="ignore"))
                ser.flush()
            finally:
                ser.close()

    def build_sys_payload(self):
        cpu_now = psutil.cpu_percent(interval=None)
        self.cpu_samples.append(cpu_now)
        window = max(1, int(self.sysmon_cpu_window_sec.get()))
        if len(self.cpu_samples) > window:
            self.cpu_samples = self.cpu_samples[-window:]
        cpu_avg = sum(self.cpu_samples) / len(self.cpu_samples)
        ram = psutil.virtual_memory().percent
        disk_path = self.sysmon_disk.get().strip() or "C:\\"
        try:
            disk = psutil.disk_usage(disk_path).percent
        except Exception:
            disk = 0.0
        up = int(time.time() - psutil.boot_time())
        dd = up // 86400
        hh = (up % 86400) // 3600
        mm = (up % 3600) // 60
        ss = up % 60
        up_s = f"{dd:03d}:{hh:02d}:{mm:02d}:{ss:02d}"
        self.normalize_sysmon_display_vars()
        cpu_sel = self.sysmon_cpu_display.get()
        if cpu_sel == "Gato":
            cpu_mode = "CAT"
        elif cpu_sel == "Caballo":
            cpu_mode = "HORSE"
        elif cpu_sel == "Loro":
            cpu_mode = "PARROT"
        else:
            cpu_mode = "NUM"
        ram_mode = "BAR" if self.sysmon_ram_display.get() == "Barra animada" else "NUM"
        disk_mode = "BAR" if self.sysmon_disk_display.get() == "Barra animada" else "NUM"
        up_mode = "BAR" if self.sysmon_up_display.get() == "Barra animada" else "NUM"
        color = self.sysmon_color.get().strip().upper()
        return (
            f"SYS;CPU={cpu_avg:0.1f}%;RAM={ram:04.1f}%;DISC={disk:04.1f}%;UP={up_s};"
            f"CPUV={cpu_mode};RAMV={ram_mode};DISCV={disk_mode};UPV={up_mode};COL={color};CATH={self.sysmon_cat_threshold.get()}"
        )

    def normalize_sysmon_display_vars(self):
        cpu_raw = self.sysmon_cpu_display.get().strip().lower()
        if cpu_raw in ("cat", "gato animado", "gato"):
            self.sysmon_cpu_display.set("Gato")
        elif cpu_raw in ("horse", "caballo"):
            self.sysmon_cpu_display.set("Caballo")
        elif cpu_raw in ("parrot", "loro"):
            self.sysmon_cpu_display.set("Loro")
        elif cpu_raw in ("numeric", "valores numericos"):
            self.sysmon_cpu_display.set("Valores Numericos")
        elif self.sysmon_cpu_display.get() not in CPU_DISPLAY_OPTS:
            self.sysmon_cpu_display.set("Gato")

        def norm_metric(v):
            raw = v.strip().lower()
            if raw in ("numeric", "valores numericos"):
                return "Valores Numericos"
            if raw in ("bar", "barra animada"):
                return "Barra animada"
            return "Valores Numericos"

        self.sysmon_ram_display.set(norm_metric(self.sysmon_ram_display.get()))
        self.sysmon_disk_display.set(norm_metric(self.sysmon_disk_display.get()))
        self.sysmon_up_display.set(norm_metric(self.sysmon_up_display.get()))

    def send_sys_once(self):
        payload = self.build_sys_payload()
        self.send_sys_line(payload)

    def download_thumb_rgb565(self, thumb_url):
        if not thumb_url:
            raise RuntimeError("No hay miniatura disponible para este video")
        resp = requests.get(thumb_url, timeout=20)
        resp.raise_for_status()
        img = Image.open(io.BytesIO(resp.content)).convert("RGB")
        src_w, src_h = img.size
        if src_w <= 0 or src_h <= 0:
            raise RuntimeError("Miniatura invalida")

        dst_w = THUMB_W
        dst_h = max(1, int(round((src_h * dst_w) / float(src_w))))
        if dst_h > THUMB_H_MAX:
            dst_h = THUMB_H_MAX
            dst_w = max(1, int(round((src_w * dst_h) / float(src_h))))

        img = img.resize((dst_w, dst_h), Image.Resampling.LANCZOS)
        raw = bytearray()
        for r, g, b in img.getdata():
            v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            raw.append(v & 0xFF)
            raw.append((v >> 8) & 0xFF)
        return bytes(raw), dst_w, dst_h

    def send_thumbnail_if_needed(self, thumb_url, force=False):
        current_video_id = self.video_id.get().strip()
        if not force and self.last_thumb_video_id == current_video_id:
            return "skip"

        rgb565, tw, th = self.download_thumb_rgb565(thumb_url)
        port = self.serial_port.get().strip()
        baud = self.baudrate.get()
        with self.serial_lock:
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = baud
            ser.timeout = 2
            ser.write_timeout = 2
            ser.rtscts = False
            ser.dsrdtr = False
            ser.rts = False
            ser.dtr = False
            ser.open()
            try:
                time.sleep(1.2)
                ser.reset_input_buffer()
                ser.write(f"THMS;W={tw};H={th};N={len(rgb565)}\n".encode("ascii"))
                ser.flush()
                time.sleep(0.05)
                chunk = 96
                for i in range(0, len(rgb565), chunk):
                    hex_data = rgb565[i:i + chunk].hex().upper()
                    ser.write(f"THMD;D={hex_data}\n".encode("ascii"))
                    ser.flush()
                    time.sleep(0.01)
                ser.write(b"THME;\n")
                ser.flush()
                time.sleep(0.05)
            finally:
                ser.close()

        self.last_thumb_video_id = current_video_id
        self.save_config()
        return "ok"

    def send_once(self, force_thumb=False):
        chv, chs = self.fetch_channel_stats()
        vdv, vdl, vdc, thumb_url = self.fetch_video_stats()
        payload = self.build_payload(chv, chs, vdv, vdl, vdc)
        self.send_payload(payload)
        video_mode_active = (self.view_mode.get() == 2 and self.mode3_target.get() == "video")
        thumb_info = self.send_thumbnail_if_needed(
            thumb_url, force=(force_thumb or video_mode_active)
        )
        self.last_payload.set(payload.strip())
        self.status.set(f"Envio OK (THM:{thumb_info})")

    def run_loop(self):
        while not self.stop_event.is_set():
            try:
                self.query_device_state()
            except (SerialException, OSError) as exc:
                self.root.after(0, lambda e=str(exc): self.status.set(f"Error lectura: {e}"))
            time.sleep(0.5)


def main():
    root = tk.Tk()
    app = AgentApp(root)
    root.protocol("WM_DELETE_WINDOW", app.exit_app)
    root.mainloop()


if __name__ == "__main__":
    main()

