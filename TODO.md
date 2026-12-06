# To do

## Check on the device

- [ ] **Calendar widget**: built and tested on the host and with a mock web
  API, but it has never run on a Tab5. Try each source: an iCal link, iCloud
  and another CalDAV server, Google sign-in (the oauth.html relay, which
  needs a Pages deploy, and the paste-back fallback), Microsoft device code,
  and several calendars merged with their colours. Watch memory with large `.ics` files (the cap is 3 MB) and that
  token refresh survives a reboot.
- [ ] **Background picture**: confirm the uploaded JPEG decodes with the right
  colours on the device, in both orientations, and that the opacity slider
  works.
- [ ] **Web flasher**: flash a Tab5 from the GitHub Pages site once, and check
  that saved settings survive an update.
- [ ] **Updates over Wi-Fi**: cut the first release, then a second one, and
  install it from the device and from the web config. Check the progress
  display, that settings survive, and that a broken image rolls back.

## Features

- [ ] More than two pages (two is a limit for now).
- [ ] Backups: optionally include Lua widgets, background pictures and
  calendar accounts. All three are kept on the device but left out. Accounts
  hold passwords and tokens, so they would need encrypting.
- [ ] Calendar: show tasks (VTODO).
- [ ] GitHub widget: optional token. Without one, GitHub allows only 60
  requests an hour.
- [ ] More widgets: Home Assistant (climate, sensors), and example Lua
  widgets to start from.
- [ ] Hide or remove the "Layout test" widget from normal builds.

## Project

- [ ] Cut the first release (Actions -> Release). Until then OTA finds
  nothing and the web flasher serves a build of `main`.
- [ ] Screenshots or photos in the README and on the Pages site.
