# Contributing to Philo

Thanks for your interest. Philo is a hobby project, open by design, and
contributions are welcome: widgets, fixes, bug reports and testing on
hardware.

## License of contributions

Philo is licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)). By
submitting a contribution you agree that it is licensed under the same terms
(inbound = outbound). This keeps every build and fork open.

Sign off your commits to certify that you wrote the change, or have the right to
submit it, per the [Developer Certificate of Origin](https://developercertificate.org/):

```
git commit -s -m "..."     # adds a Signed-off-by line
```

New source files should carry an SPDX header:

```c
// SPDX-License-Identifier: GPL-3.0-or-later
```

Code taken from another project keeps its original license header. Don't
relicense other people's code; only your own additions are GPL. `lib/lua` is
stock Lua (MIT) and stays untouched.

## How we work

- **One topic per pull request.** Small, focused changes that do one thing are
  easy to review and easy to revert. Open a separate PR per concern.
- **Discuss next steps, keep the change scoped.** It's great to note what could
  come next in the PR description; just don't bundle it into the same diff.
- **Prefer pulling in a library over hand-rolling.** If a maintained library
  solves it, depend on it. Pin it to an exact version in `platformio.ini`, and
  credit it in the README's Acknowledgments.
- **Don't regress what ships.** Philo runs on real devices that update
  themselves over the air. Keep the native tests and the `tab5` build passing,
  and keep saved settings and backups loading.
- **Say what you tested.** State what you built, whether you flashed it, and
  what you could not test on hardware.

## Coding standards

Match the code around you. In general:

- **Style.** Two-space indents, opening braces on the same line, `camelCase`
  for functions and variables, `kName` for constants, `UPPER_CASE` for macros.
  Put file-local code in an anonymous namespace.
- **Where code goes.** Logic that doesn't need the device (config, layout,
  pairing, backups, feed parsers, update version checks) lives in `lib/core`
  with native tests. Board code stays in `src/hal/`.
- **Widgets.** One file in `src/widgets/`; read [docs/WIDGETS.md](docs/WIDGETS.md)
  first. On-screen text is ASCII only, colours come from `ui::color::`, and a
  widget never blocks: it reads `feeds::` snapshots in its tick and never
  fetches anything itself.
- **The look.** Pastel blue and green, full background pictures, dark text, and
  a night mode. No neon or cyberpunk styling.
- **LVGL.** In an event handler, defer anything that deletes objects with
  `ui::later()`.
- **Untrusted input.** Everything from the network, the web config, an SD card
  or a Lua script is untrusted. Bounds-check it, and never let a bad response
  crash the device.
- **Settings.** Saved config must survive an update. Give new fields a safe
  default, accept their absence when loading, and keep the device settings,
  web config and backups in step.
- **Secrets.** Never log Wi-Fi passwords, calendar tokens or keys, and keep
  them out of backups.
- **Comments.** Explain *why*, not what: the hardware quirk, the upstream
  behavior being matched, the bug a check prevents.
- **Dependencies.** Pin exact versions. No floating `@^1` ranges or branch
  names.
- **Warnings.** Don't add compiler warnings, and don't silence one without a
  comment saying why it's safe.

## Using AI

AI tools are welcome here; much of Philo was written with one. The same rules
apply to AI-assisted code as to any other, plus a few more:

- **You are the author.** If you submit it, you are responsible for it. Read
  and understand every line before opening a PR, and be ready to explain and
  change it in review. "The AI wrote it" is not an answer to a review comment.
- **Say so.** Mention in the PR when a substantial part was written by an AI
  tool. A `Co-Authored-By` line in the commit is fine.
- **Evidence, not claims.** Don't say something works on hardware unless you
  ran it there, and say what you saw (a serial log, a photo). Built, flashed
  and untested are different things; say which.
- **No invented facts.** AI tools make up register addresses, API fields and
  library calls that look right. Check each against a datasheet, the upstream
  source or the library's headers.
- **Keep it scoped.** AI tools like to refactor, rename and reformat code they
  were not asked to touch. Trim that out before submitting.
- **Mind the license.** Don't paste in code an AI reproduced from another
  project unless you know where it came from and its license is compatible
  with GPL-3.0, and credit it.
- **No secrets.** Don't give an AI tool keys, passwords or someone else's
  personal data, and check generated logs and configs before committing.

The project's own AI working instructions live in [AGENTS.md](AGENTS.md).

## Building and testing

See the README's Build section. Before opening a PR, run the native tests and
build the firmware (one after the other: they share `.pio/build`):

```
pio test -e native
pio run -e tab5
```

CI runs both on every push to a pull request, and a PR must have a passing
Build before it can be merged. The Build also checks a PR against the rules
above that a machine can check: a missing sign-off, a new source file without
an SPDX header, an unpinned dependency or a committed key fails it. Run the
same check locally before pushing:

```
python3 tools/pr_guidelines.py origin/main HEAD
```

## Pull requests and releases

Open pull requests against `main`. Only the maintainer and the project's GitHub
Actions push to `main` directly; every other change arrives as a PR.

Releases are cut by the maintainer with the **Release** workflow (Actions ->
Release -> Run workflow, with the version). It tests, builds, signs the update
image, tags and publishes; devices then offer the update, and the web flasher
picks it up. The signing key is the `OTA_SIGNING_KEY` secret of the `release`
environment, and only its public half (`src/ota_signing_pubkey.h`) is in the
repository. Never commit the private key: a device accepts only images signed
with it, so a leaked key would let anyone push firmware to every Philo.

### Built-in calendar sign-in clients

So users can sign in to Google or Microsoft without registering anything,
builds carry Philo's own sign-in clients from repository secrets (read by
`tools/set_app_version.py`; for local builds, a git-ignored
`oauth_clients.env` with the same `KEY=value` lines). Without them, users
must add a client of their own. The maintainer sets them up once:

- **Google** (`PHILO_GOOGLE_CLIENT_ID`, `PHILO_GOOGLE_CLIENT_SECRET`): in
  Google Cloud, enable the Google Calendar API and set up the consent screen
  (External, app name Philo, homepage
  `https://oumike.github.io/philo-dashboard/`, privacy policy
  `https://oumike.github.io/philo-dashboard/privacy.html`, authorized domain
  `oumike.github.io`, scope `.../auth/calendar.readonly`). Create an OAuth
  client of type **Web application** with the authorized redirect URI
  `https://oumike.github.io/philo-dashboard/oauth.html`. Publish the app
  ("In production"). Until Google verifies it (a sensitive scope: verify
  the domain in Search Console and send a short demo video), users see an
  "unverified app" warning and at most 100 can sign in.
- **Microsoft** (`PHILO_MS_CLIENT_ID`): in Entra ID, register an app for
  any organisation and personal Microsoft accounts, turn on **Allow public
  client flows**, and add the delegated Microsoft Graph permission
  `Calendars.Read`. There is no secret.

The client secret ends up in the firmware, where it can be read out; that is
accepted, as every sign-in also needs the one-time PKCE key kept on the
device, and Google only returns to the relay page above.

Describe the user-facing effect of each change in the PR, and call out
anything users need to know, such as a settings change or a USB reflash.

## Reporting issues

Bug reports and widget ideas are welcome in the issue tracker. Please include
your firmware version (device settings, or the web config's Device tab) and
steps to reproduce, and a serial log if you have one.
