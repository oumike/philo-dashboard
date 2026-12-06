# Philo

A desktop dashboard for the **M5Stack Tab5**: a grid of widgets you arrange from your browser.

## Features

- **Widgets** in four sizes: full, half, quarter and eighth screen. Arranged on two swipeable pages (one screen each) that can cycle automatically. Weather (Open-Meteo), stocks (Yahoo Finance) and GitHub use live data.
- **Rotation**: landscape or portrait (either way up), or follow the tilt sensor.
- **Look**: pastel blue/green painted backgrounds with frosted cards and dark text. Night mode reverses it. Theme can be Day, Night or Auto (night from 20:00 to 07:00). Or upload your own background picture (Settings, Background); the browser crops it for both orientations, and an opacity slider fades it into the plain day/night colour. Pictures are kept on the device, not in backups.
- **Web config** at `http://philo.local`. To get in, either enter the 4-digit one-time code shown on the device or tap **Allow** on it. Tabs: Layout (drag widgets onto a preview of both pages, in either orientation; tap one for its size and options; the widget list below adds widgets and edits Lua ones), Settings, Wi-Fi, Backup, Device.
- **Onboarding**: join Wi-Fi on the device with the on-screen keyboard, or connect your phone to the `Philo-AP` hotspot (it goes away once the device joins Wi-Fi; the web config stays reachable at `philo.local`) (QR code on screen) and open `192.168.4.1`. You can also restore from an SD backup.
- **Calendar widget**: an agenda (next event at eighth size; a month grid as well at full size) from one calendar. Sources, added under Layout, Calendar accounts:
  - **iCal link** (Google's secret address, Outlook's published calendar, any `.ics`/`webcal://`): paste it in the widget's options; no account needed.
  - **CalDAV**: iCloud, Fastmail, Yahoo, Nextcloud and other servers. Most need an app-specific password.
  - **Google**: create a "Desktop app" OAuth client in Google Cloud (Calendar API on, consent screen published, or sign-in lasts only 7 days). Sign in from the web page, then paste back the `http://127.0.0.1/...` address Google lands on.
  - **Microsoft 365 / Outlook.com**: register an app in Entra ID with "Allow public client flows" and the `Calendars.Read` permission; sign in with the code the web page shows.

  Accounts and their passwords/tokens stay on the device and are not in backups.
- **Lua widgets**: write your own widgets in Lua in the browser, with web fetches and JSON. See [docs/WIDGETS.md](docs/WIDGETS.md#lua-widgets).
- **Backup/restore**: download/upload from the web, or save/restore to the SD card from the device or the web.
- Long-press the dashboard to open device settings.

## Install

Flash from the browser (Chrome or Edge) at **https://oumike.github.io/philo-dashboard/**. It is built from `main` by `.github/workflows/pages.yml` and keeps your settings when updating.

## Build

```sh
scripts/build-upload-monitor.sh       # build, flash and open the monitor
scripts/build-upload-monitor.sh -B    # build only (-T runs the core tests first)
scripts/build-upload-monitor.sh -h    # all options
```

The script checks the port holds an ESP32-P4 before flashing, and skips
PlatformIO post-releases (e.g. 6.2.0.post1), which the platform rejects.
By hand: `pio run -e tab5`, `pio test -e native`, `pio run -e tab5 -t upload`.

## Adding widgets

See [docs/WIDGETS.md](docs/WIDGETS.md). Each widget is one self-registering C++ file, or a Lua script uploaded from the web config.

Open work is listed in [TODO.md](TODO.md).
