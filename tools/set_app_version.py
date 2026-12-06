# SPDX-License-Identifier: GPL-3.0-or-later
# Injects PHILO_VERSION into the build from the VERSION file (as camillia-mt
# and monster-cyberspace do), so a release only has to change that file. The
# leading 'v' is dropped: the firmware adds it where it shows the version.
Import("env")  # noqa: F821  - injected by PlatformIO/SCons

import os

path = os.path.join(env.subst("$PROJECT_DIR"), "VERSION")  # noqa: F821
try:
    with open(path, "r", encoding="utf-8") as fh:
        version = fh.read().strip()
except OSError:
    version = ""
version = version[1:] if version.startswith("v") else version
env.Append(CPPDEFINES=[("PHILO_VERSION", env.StringifyMacro(version or "0.0.0-dev"))])  # noqa: F821
