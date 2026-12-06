# To do

## Check on the device

- [ ] **Calendar widget**: built and tested on the host and with a mock web
  API, but it has never run on a Tab5. Try each source: an iCal link, iCloud
  and another CalDAV server, Google sign-in (paste-back step), and Microsoft
  device code. Watch memory with large `.ics` files (the cap is 3 MB) and that
  token refresh survives a reboot.
- [ ] **Background picture**: confirm the uploaded JPEG decodes with the right
  colours on the device, in both orientations, and that the opacity slider
  works.
- [ ] **Web flasher**: flash a Tab5 from the GitHub Pages site once, and check
  that saved settings survive an update.

## Features

- [ ] More than two pages (two is a limit for now).
- [ ] Updates over Wi-Fi (OTA) from the web config or GitHub releases;
  today it is USB only.
- [ ] Backups: optionally include Lua widgets, background pictures and
  calendar accounts. All three are kept on the device but left out. Accounts
  hold passwords and tokens, so they would need encrypting.
- [ ] Calendar: merge several calendars into one widget; show tasks (VTODO).
- [ ] GitHub widget: optional token. Without one, GitHub allows only 60
  requests an hour.
- [ ] More widgets: Home Assistant (climate, sensors), and example Lua
  widgets to start from.
- [ ] Hide or remove the "Layout test" widget from normal builds.

## Project

- [ ] Versioning and releases: the version is fixed at `0.1.0` in
  `platformio.ini`. Tag releases and attach the binaries.
- [ ] CI: run `pio test -e native` on every push, as well as the firmware
  build the Pages workflow already does.
- [ ] Screenshots or photos in the README and on the Pages site.
