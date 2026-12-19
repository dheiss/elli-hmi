"""
Firmware-Kennung aus Git in den Build einbauen.

Wird von platformio.ini als pre-Skript eingebunden und setzt drei Makros:
FW_COMMIT, FW_BRANCH und FW_BUILD_TIME. Ohne diese Angaben laesst sich nach
einem OTA-Update nicht feststellen, welcher Stand tatsaechlich auf dem Geraet
laeuft -- genau die Frage, die sonst jedes Mal offen bleibt.

Laeuft auch ohne Git (dann "unbekannt") und im CI, wo HEAD abgekoppelt ist
und der Branchname aus GITHUB_REF_NAME kommt.
"""

import os
import subprocess
from datetime import datetime, timezone

Import("env")  # noqa: F821  (von PlatformIO bereitgestellt)


def git(*args, default=""):
    try:
        out = subprocess.check_output(
            ["git"] + list(args),
            stderr=subprocess.DEVNULL,
            universal_newlines=True,
        )
        return out.strip()
    except Exception:
        return default


commit = git("rev-parse", "--short=7", "HEAD", default="unbekannt")

# Ein Plus markiert nicht eingecheckte Aenderungen. Ohne das sieht ein
# lokaler Testbuild aus wie der saubere Stand aus dem Repository.
if commit != "unbekannt" and git("status", "--porcelain"):
    commit += "+"

# Im CI ist HEAD abgekoppelt, "rev-parse --abbrev-ref" liefert dort nur "HEAD".
branch = os.environ.get("GITHUB_REF_NAME") or git(
    "rev-parse", "--abbrev-ref", "HEAD", default="?"
)

built = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M UTC")

env.Append(  # noqa: F821
    CPPDEFINES=[
        ("FW_COMMIT", env.StringifyMacro(commit)),       # noqa: F821
        ("FW_BRANCH", env.StringifyMacro(branch)),       # noqa: F821
        ("FW_BUILD_TIME", env.StringifyMacro(built)),    # noqa: F821
    ]
)

print("Firmware-Kennung: %s (%s), gebaut %s" % (commit, branch, built))
