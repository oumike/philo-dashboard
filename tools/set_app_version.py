# SPDX-License-Identifier: GPL-3.0-or-later
# Injects PHILO_VERSION into the build from the VERSION file (as camillia-mt
# and monster-cyberspace do), so a release only has to change that file. The
# leading 'v' is dropped: the firmware adds it where it shows the version.
# Also injects the built-in sign-in clients (below).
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

# Philo's own Google / Microsoft sign-in clients (src/calendars.cpp), so users
# don't have to register their own. From the environment (CI: repository
# secrets), or for local builds a git-ignored oauth_clients.env with KEY=value
# lines. Without them, accounts need their own client, as before.
clients = {}
local = os.path.join(env.subst("$PROJECT_DIR"), "oauth_clients.env")  # noqa: F821
if os.path.exists(local):
    with open(local, "r", encoding="utf-8") as fh:
        for line in fh:
            key, sep, value = line.strip().partition("=")
            if sep and not key.startswith("#"):
                clients[key.strip()] = value.strip()
for key in ("PHILO_GOOGLE_CLIENT_ID", "PHILO_GOOGLE_CLIENT_SECRET", "PHILO_MS_CLIENT_ID"):
    value = os.environ.get(key) or clients.get(key, "")
    if value:
        env.Append(CPPDEFINES=[(key, env.StringifyMacro(value))])  # noqa: F821
