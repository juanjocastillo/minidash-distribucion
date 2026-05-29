import shutil
from pathlib import Path
Import("env")

VERSION = "V1_2"
OUTPUT_NAME = f"MiniDash_{VERSION}.bin"

def after_build(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    src = build_dir / "firmware.bin"
    if not src.exists():
        print(f"[post] firmware.bin no encontrado en {build_dir}")
        return
    out = build_dir / OUTPUT_NAME
    shutil.copy2(src, out)
    print(f"[post] bin versionado: {out}")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", after_build)
