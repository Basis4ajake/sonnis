# Security policy

## Supported versions

Only the latest release receives fixes. Sonnis is a hobby project; there are
no long-term support branches.

| Version | Supported |
|---|---|
| latest release | yes |
| anything older | no - please update |

## Reporting a vulnerability

Please report security problems **privately** through GitHub's private
vulnerability reporting: open the repository's **Security** tab and choose
**Report a vulnerability**.

Do not open a public issue for a security problem, and please do not send
reports by e-mail or social media. Include the Sonnis version (Settings, the
"Sonnis x.y.z" row), whether it is a release or a dev build, and the steps to
reproduce. Remove room names and network addresses from any log you attach.

You can expect an acknowledgement within about two weeks. This is a
volunteer project, so fixes are best effort.

## Security-relevant design

The full review is in [docs/AUDIT.md](docs/AUDIT.md). In short:

### Network exposure

- Sonnis is a **client**. It talks to Sonos speakers on the local network over
  plain HTTP (TCP 1400) and SSDP (UDP 1900). It never contacts the internet,
  has no telemetry and no update check.
- It listens on the network in exactly one situation: while the
  **Network log** screen is open, a small HTTP server on TCP port 8080 serves
  the app's own debug log, read-only, to anyone on the same network. It stops
  when you leave that screen. The log contains speaker addresses and room
  names.
- UPnP has no authentication. Any device on your network can pretend to be a
  speaker, so everything a "speaker" sends is treated as untrusted.

### Untrusted input

Everything read from the network or from the SD card is length-checked and
size-capped: HTTP responses, XML, album-art images, settings and history
files. These parsers are covered by host tests that run under
AddressSanitizer and UndefinedBehaviorSanitizer (see
[docs/TESTING.md](docs/TESTING.md)).

### What is and is not in a release build

- Release builds (`make`, and every published `.3dsx`, `.cia` and ZIP)
  **cannot write to the SD card from the network** and cannot serve crash
  dumps. That code is removed at compile time, not switched off, and CI
  checks every release artifact for it.
- Dev builds (`make DEV=1`, never published) add Wi-Fi app upload and crash
  dump download for the developer's own console. See the dev-build notes in
  the README before using one on a shared network.
- Sound playback code is only built with `make SOUND=1` and is not in
  published builds. No audio recordings are distributed with Sonnis.

### Stored data

Settings, play history and the debug log are plain-text files under
`sdmc:/3ds/sonnis/`. The SD card's FAT file system has no permissions, so
they are readable by any other homebrew on the console and by anyone holding
the card.
