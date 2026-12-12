# Security policy

## Supported versions

Only the latest release gets fixes. Please update to it before reporting.

| Version | Supported |
|---|---|
| 1.0.x (latest) | Yes |
| Dev builds (`make DEV=1`) | No, never published |

## Reporting a problem

Please report security problems **privately** through GitHub's private
vulnerability reporting: open the repository's **Security** tab and choose
**Report a vulnerability**. Don't open a public issue for a security problem.

Include the Sonnis version, your console model, and steps to reproduce. A
crafted network response or file that triggers the problem is very helpful.

## Security-relevant design

### Network exposure
- **Outbound, local network.** Sonnis talks plain HTTP (UPnP/SOAP) to
  Sonos speakers on TCP port 1400, sends SSDP discovery on UDP 1900
  multicast, and, when SSDP finds nothing, scans the local /24 subnet for
  port 1400. Speaker traffic has no TLS and uses no accounts or credentials.
- **Outbound, internet: the update check, only when asked.** **Settings →
  Check for updates** makes one HTTPS GET to
  `api.github.com/repos/Basis4ajake/sonnis/releases/latest`, through the
  console's own HTTP service, which does the TLS and certificate checking
  (verification is never disabled). Nothing is sent but the request itself.
  The reply is read into a fixed 16 KB buffer and only the `tag_name` is
  used, and only if it is a plain `vMAJOR.MINOR.PATCH` tag; the result is
  compared with the running version and shown in Settings. **Nothing is
  downloaded, installed or executed**, and the app never checks on its own.
- **Inbound: the log server.** While **START → Network log** is open, the
  app listens on TCP port 8080. Release builds serve only the read-only
  network log. The server stops when the screen closes.
- **Dev builds only:** `make DEV=1` adds unauthenticated `PUT /install` (replaces
  the app on the SD card, capped at 8 MB) and crash-dump downloads (`/dumps`).
  Anyone on the same Wi-Fi could use them while the log screen is open. Dev
  builds are for the developer's own device and are never published; CI
  fails a release build that contains these endpoints.

### Untrusted input
All of the following are treated as untrusted and must be length-checked and
bounded before copying or allocating:
- HTTP responses from speakers, including chunked transfer encoding, SOAP/XML
  bodies (track metadata, browse results, zone topology) and SSDP replies.
  Any device on the LAN can answer as a "speaker".
- Album art downloads, decoded by the bundled `stb_image` (JPEG and PNG only)
  and resized to a fixed size.
- Requests to the log server.
- The GitHub release JSON fetched by **Check for updates** (read into a
  fixed 16 KB buffer; only a strict `vN.N.N` tag is accepted).
- `settings.ini` and `history.txt` on the SD card, which users may edit.

### Release builds and distribution
- Releases are built by GitHub Actions from a tagged commit, in a
  devkitARM container pinned by digest. The CIA tools are built from
  reviewed commits and checked against hashes. A release is created as a
  draft and published by hand.
- Release assets are `sonnis-<version>.zip`, `sonnis.3dsx` and `sonnis.cia`.
- The QR code in the README (`meta/install-qr.png`) points FBI at
  `https://github.com/Basis4ajake/sonnis/releases/latest/download/sonnis.cia`,
  so it always installs the newest published release from this repository.
