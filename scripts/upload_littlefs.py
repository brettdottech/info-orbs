###########################################################################################################
# This script will automatically be called by PlatformIO during the build process (as pre-action script)
# It is responsible for uploading the files to littleFS
#
# You do NOT need to run it manually
###########################################################################################################

import os
import subprocess
import sys

Import("env")

def before_upload(source, target, env):
    if os.environ.get("SKIP_UPLOADFS", "").lower() in ("1", "true", "yes"):
        print("Skipping LittleFS upload (SKIP_UPLOADFS is set).")
        return
    cmd = [sys.executable, "-m", "platformio", "run", "--target", "uploadfs"]
    pioenv = env.get("PIOENV")
    if pioenv:
        cmd.extend(["-e", pioenv])
    upload_port = env.get("UPLOAD_PORT")
    if upload_port:
        cmd.extend(["--upload-port", upload_port])
    print("Running LittleFS upload:", " ".join(cmd))
    subprocess.run(cmd, check=False)

env.AddPreAction("upload", before_upload)