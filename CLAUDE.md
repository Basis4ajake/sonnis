# Sonnis

A Nintendo 2DS/3DS homebrew app (C, libctru + citro2d) that controls Sonos
speakers over the local network using their UPnP/SOAP interface on port 1400.
See README.md for features and ARCHITECTURE.md for the design.

## Build and test

- Needs devkitPro with devkitARM and libctru, or Docker:
  `docker run --rm -u $(id -u):$(id -g) -v "$PWD":/src -w /src devkitpro/devkitarm make`
- `make` builds the release `sonnis.3dsx`. `make DEV=1` builds `sonnis-dev.3dsx`
  with the unauthenticated upload/dump endpoints. `make dist` builds the SD-card
  zip. `make cia` builds `sonnis.cia` (run `sh tools/get_ctr_tools.sh` first).
- There is no automated test suite. CI (`.github/workflows/build.yml`) builds
  release, CIA and dev builds and checks the release build has no dev-only
  code. Behaviour is tested on real 2DS hardware.

## Releasing

1. Bump `VERSION` in the Makefile and write `release-notes/v<version>.md`.
2. Push tag `v<version>`; CI creates a **draft** release with the assets.
3. Review the draft and publish it by hand.

Keep the CIA asset named exactly **`sonnis.cia`** in every release. The README's
QR code (`meta/install-qr.png`, made by `tools/make_qr.py`) and app-store
listings use the `releases/latest/download/sonnis.cia` link, which breaks if
the name changes. Keep `.3dsx` and `.cia` as separate assets too.

Third-party catalogues that list the app may require AI-assisted development
to be declared; this project's commits carry AI co-author trailers.

## Rules

- **Stands alone:** don't mention, credit or compare other projects or
  repositories of the maintainer in code, comments, docs, commits or PRs.
- **Treat the repo as public:** never commit secrets, `.env` files, personal
  details (names, emails, real IP/MAC addresses, device IDs, home network
  details), build-machine paths, real logs, settings files, crash dumps or
  screenshots from real systems. Use made-up values (192.0.2.x, example.com).
- **Untrusted input:** speaker HTTP/XML/SSDP responses, album art, log-server
  requests and SD-card files are untrusted. Bound every copy, check lengths,
  cap allocations.
- **Files:** create files and folders owner-only (0600/0700) where the OS
  has permissions.
- **Dev builds never ship.** Dev-only endpoints must stay behind `DEV=1`.
- **CI:** least-privilege permissions; first-party actions only, or third-party
  ones pinned to a full commit SHA; toolchains pinned.
- Fix code-scanning (CodeQL) findings rather than dismissing them.
- Keep README.md, ARCHITECTURE.md, SECURITY.md and this file current when the
  code changes. Review the whole diff against these rules before pushing.
