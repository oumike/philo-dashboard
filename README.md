# Philo

A desktop dashboard for the **M5Stack Tab5**: a grid of widgets you arrange from your browser.

## Features

- **Widgets** in four sizes: full, half, quarter and eighth screen. Arranged on two swipeable pages (one screen each) that can cycle automatically. Weather (Open-Meteo), stocks (Yahoo Finance) and GitHub use live data.
- **Rotation**: landscape or portrait (either way up), or follow the tilt sensor.
- **Look**: pastel blue/green painted backgrounds with frosted cards and dark text. Night mode reverses it. Theme can be Day, Night or Auto (night from 20:00 to 07:00). Or upload your own background picture (Settings, Background); the browser crops it for both orientations, and an opacity slider fades it into the plain day/night colour. Pictures are kept on the device, not in backups.
- **Web config** at `http://philo.local`. To get in, either enter the 4-digit one-time code shown on the device or tap **Allow** on it. Tabs: Layout (drag widgets onto a preview of both pages, in either orientation; tap one for its size and options; the widget list below adds widgets and edits Lua ones), Settings, Wi-Fi, Backup, Device.
- **Onboarding**: join Wi-Fi on the device with the on-screen keyboard, or connect your phone to the `Philo-AP` hotspot (it goes away once the device joins Wi-Fi; the web config stays reachable at `philo.local`) (QR code on screen) and open `192.168.4.1`. You can also restore from an SD backup.
- **Calendar widget**: an agenda (next event at eighth size; a month grid as well at full size) merging up to six calendars, each in its own colour. Sources, added under Layout, Calendar accounts:
  - **iCal link** (Google's secret address, Outlook's published calendar, any `.ics`/`webcal://`): paste it in the widget's options; no account needed.
  - **CalDAV**: iCloud, Fastmail, Yahoo, mailbox.org, Posteo, GMX, Nextcloud and other servers. Most need an app-specific password.
  - **Google**: add the account and sign in from the web page. Google sends the tab back through [site/oauth.html](site/oauth.html), which only hands the sign-in to the dashboard you started from; if the tab doesn't come back, paste its address into the sign-in window. Read-only; see the [privacy policy](site/privacy.html).
  - **Microsoft 365 / Outlook.com**: add the account and sign in with the code the web page shows.
  - Both use Philo's own sign-in clients, built in from repository secrets (see [CONTRIBUTING.md](CONTRIBUTING.md)). Builds without them, or anyone who prefers, can use a client of their own under "Use your own sign-in client" in the account dialog.

  Accounts and their passwords/tokens stay on the device and are not in backups.
- **moshi-hook widget**: watches the coding agents on a computer running [Moshi](https://getmoshi.app)'s `moshi-hook`: how many are waiting, working or done, which ones need you, and usage. Tap it to approve or deny a request, pick a plan option or answer a question. Add hosts under Layout, moshi-hook hosts: turn on SSH (Remote Login on macOS) on the host, put the device's key line (shown there) in `~/.ssh/authorized_keys` on the host, add the host's address and user, then check and trust its host key the first time it connects. The key and hosts stay on the device and are not in backups.
- **Lua widgets**: write your own widgets in Lua in the browser, with web fetches and JSON. See [docs/WIDGETS.md](docs/WIDGETS.md#lua-widgets).
- **Updates over Wi-Fi**: the device checks GitHub for a new release after joining Wi-Fi and then daily. Install it from device settings (Updates) or the web config's Device tab, or turn on automatic installs. Images are signed and checked before they boot, a release that fails to start rolls back, and settings are kept.
- **Backup/restore**: download/upload from the web, or save/restore to the SD card from the device or the web.
- Long-press the dashboard to open device settings.

## Install

Flash from the browser (Chrome or Edge) at **https://oumike.github.io/philo-dashboard/**. It serves the newest [release](https://github.com/oumike/philo-dashboard/releases) (or a build of `main` before the first one) and keeps your settings. After that, updates come over Wi-Fi.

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

## Releases

The version lives in `VERSION`. Releases are cut with the **Release** workflow
(Actions -> Release -> Run workflow), which runs `scripts/release.sh --release`:
it tests, builds, signs the over-the-air image with the `OTA_SIGNING_KEY`
secret, tags and publishes. `scripts/release.sh --dist-only` builds the same
images into `dist/` locally. Every push and pull request is built by
`.github/workflows/build.yml`.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Open work is listed in [TODO.md](TODO.md).

## License

Philo is free software under the [GNU General Public License v3.0 or later](LICENSE).

### Acknowledgments

- [LVGL](https://lvgl.io) (MIT)
- [ArduinoJson](https://arduinojson.org) (MIT)
- [Lua](https://www.lua.org) 5.4 (MIT), in `lib/lua`
- [LibSSH-ESP32](https://github.com/ewpa/LibSSH-ESP32) 5.10.0 (LGPL-2.1), for the moshi-hook widget
- [Montserrat](https://github.com/JulietaUla/Montserrat) font (SIL OFL 1.1)
- [pioarduino](https://github.com/pioarduino/platform-espressif32) / Arduino-ESP32 and ESP-IDF (Apache-2.0)
- [ESP Web Tools](https://esphome.github.io/esp-web-tools/) for the web flasher (Apache-2.0)
- [Open-Meteo](https://open-meteo.com) weather data (CC BY 4.0)
- Over-the-air updates and the release tooling follow [monster-cyberspace](https://github.com/oumike/monster-cyberspace) and [camillia-mt](https://github.com/oumike/camillia-mt)
- The moshi-hook widget's SSH link, gateway protocol and approval cards are ported from [rhino-moshi](https://github.com/oumike/rhino-moshi)
