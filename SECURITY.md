# Security policy

## Supported versions

Only the latest release receives fixes. Versions 1.0.x have known
security and reliability issues that 1.1.0 fixes. Sonnis is a hobby project; there are
no long-term support branches.

| Version | Supported |
|---|---|
| 1.1.x (latest) | yes |
| 1.0.x | no - please update to 1.1.0 or later |
| Dev builds (`make DEV=1`) | no - never published |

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
  plain HTTP (TCP 1400) and SSDP (UDP 1900); when SSDP finds nothing, it
  scans the local /24 subnet for port 1400. For speakers it contacts only IP
  addresses: speakers on the LAN, and any plain-http IP address that an
  album-art link from a speaker names (no DNS). It has no telemetry.
- The one internet request is **Settings → Check for updates**, and only
  when the user picks it: one HTTPS GET to
  `api.github.com/repos/Basis4ajake/sonnis/releases/latest`, made with
  libcurl and mbedTLS (TLS 1.2; the console's own HTTPS service is too old
  for GitHub). The certificate and host name are always checked against a
  short built-in list of certificate authorities (`source/update_roots.h`),
  redirects are not followed, and nothing is sent but the request itself.
  Certificate dates are checked against the console's clock. The reply is read into a fixed 16 KB buffer; only
  `tag_name` is used, and only if it is a plain `vMAJOR.MINOR.PATCH` tag. It
  is compared with the running version and shown in Settings. **Nothing is
  downloaded, installed or executed.**
- It listens on the network in exactly one situation: while the
  **Network log** screen is open, a small HTTP server on TCP port 8080 serves
  the last 128 KB of the app's own debug log, read-only, to anyone on the
  same network. It stops when you leave that screen. The log contains
  speaker addresses, room names and request paths (query strings, which can
  identify tracks or streaming accounts, are removed before logging). The
  server handles one request at a time and drops clients that are slow,
  silent or stop reading after a few seconds, so a misbehaving device cannot
  hang the app.
- UPnP has no authentication. Any device on your network can pretend to be a
  speaker, so everything a "speaker" sends is treated as untrusted.

### Untrusted input

Everything read from the network or from the SD card is length-checked and
size-capped: HTTP responses, XML, album-art images, the update check's
GitHub reply, settings and history files. These parsers are covered by host tests that run under
AddressSanitizer and UndefinedBehaviorSanitizer (see
[docs/TESTING.md](docs/TESTING.md)).

### What is and is not in a release build

- Release builds (`make`, and every published `.3dsx`, `.cia` and ZIP)
  **cannot write to the SD card from the network** and cannot serve crash
  dumps. That code is removed at compile time, not switched off, and CI
  checks every release artifact for it.
- Dev builds (`make DEV=1`, never published) add Wi-Fi app upload and crash
  dump download for the developer's own console. These stay **off** until
  someone presses Y on the console's Network log screen, which shows a
  random one-session token; every dev request must carry it, and five wrong
  tokens switch the endpoints off again. The token protects against other
  devices on the network, not against someone who can see the screen or
  watch the plain-HTTP traffic; use dev builds on networks you trust.
  File names in these requests never become paths: an upload is saved under
  a fixed name from a built-in list (the app, or one of the known sound-bite
  names), and a crash dump is served only if the dump folder lists that exact
  name, using the folder's own entry.
- Sound playback code is only built with `make SOUND=1` and is not in
  published builds. No audio recordings are distributed with Sonnis.
- `tools/verify_release.py` checks the `.3dsx`, the `.cia` (after
  decompressing its code) and the ZIP for dev-only and sound-only code; CI
  runs it on every build and before creating a release, and proves on a dev
  build that it still detects that code.

### Stored data

Settings, play history and the debug log are plain-text files under
`sdmc:/3ds/sonnis/`. The SD card's FAT file system has no permissions, so
they are readable by any other homebrew on the console and by anyone holding
the card. `settings.ini` holds speaker IDs (derived from their MAC addresses)
and IP addresses; `history.txt` holds what was played, including playback
URIs; `debug.log` (rotated at 256 KB, one old copy kept as `debug.old.log`)
holds network events. Review them before sharing them in a bug report.
The app still asks for owner-only files (0600) and folders (0700) when it
creates them (`source/file_util.h`); FAT ignores this, but the host tests
check it.

### Supply chain

- The toolchain image is pinned by digest; every GitHub Action is pinned to
  a full commit SHA; Dependabot proposes action updates for review.
- The CIA tools (makerom, bannertool) are built from source at reviewed,
  hash-checked commits (`tools/get_ctr_tools.sh`).
- The only vendored library is `stb_image` (JPEG and PNG decoders only,
  inputs capped at 2 MB, 4096 pixels per side and 2048 x 2048 pixels in
  total, checked from the image header before decoding).
- Workflows run with a read-only token; only the tag-triggered job that
  creates a *draft* release can write, and releases carry SHA-256 checksums.
  A person reviews each draft and publishes it by hand.
- The QR code in the README (`meta/install-qr.png`) points FBI at
  `https://github.com/Basis4ajake/sonnis/releases/latest/download/sonnis.cia`,
  so it always installs the newest published release from this repository.
  See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licences.
