# Gives the OTA password of include/secrets.h to the upload over Wi-Fi.
import re
from pathlib import Path

Import("env")

secrets = Path(env.subst("$PROJECT_DIR"), "include", "secrets.h")
if secrets.is_file():
    match = re.search(r'^\s*#define\s+OTA_PASSWORD\s+"(.*?)"', secrets.read_text(encoding="utf-8"), re.M)
    if match:
        # A list item stays one argument, spaces included: SCons adds the quotes.
        env.Append(UPLOAD_FLAGS=["--auth=" + match.group(1).replace("$", "$$")])
else:
    print("include/secrets.h is missing: copy secrets.example.h to update over Wi-Fi")
