"""PlatformIO hook: close the capture listener before uploading, to free the port."""

import subprocess

Import("env")  # noqa: F821 - provided by PlatformIO


def stop_listener(source, target, env):
    script = env.subst("$PROJECT_DIR/tools/diag1/diag1_escuchar.py")
    subprocess.run([env.subst("$PYTHONEXE"), script, "--detener"], check=False)


env.AddPreAction("upload", stop_listener)  # noqa: F821
