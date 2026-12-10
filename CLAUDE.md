# Sonnis

A Sonos remote for the Nintendo 2DS / 3DS family: homebrew, written in C,
about 6,700 lines in `source/`. It controls speakers over their local
UPnP/SOAP interface (TCP 1400). See `README.md` for users and
`ARCHITECTURE.md` for the design.

## Build and test

```sh
make test          # host tests: parsers, fake speaker, log server, fuzz loops (ASan + UBSan); no devkitARM needed
make               # release build -> sonnis.3dsx   (needs devkitARM + libctru)
make DEV=1         # dev build -> sonnis-dev.3dsx   (adds Wi-Fi upload / crash dumps; never publish)
make cia           # sonnis.cia (run `sh tools/get_ctr_tools.sh` once first)
make dist          # dist/sonnis-<version>.zip
make verify-release   # tools/verify_release.py on the .3dsx, .cia and ZIP
make -C tests fuzz    # longer randomized parser fuzzing (seed printed)
python3 tools/serve_test.py sonnis.cia   # install a local build on a 3DS by QR code (FBI)
```

Test builds on a console are installed by QR code with FBI: push a tag
`test-<short-commit>` for a public test pre-release, or serve a local build
with `tools/serve_test.py`. See `docs/HARDWARE_TESTING.md`.

Run `make clean` when toggling `SOUND=1`. CI uses the `devkitpro/devkitarm`
container pinned by digest in `.github/workflows/build.yml`; use the same
image locally.

Details: `docs/TESTING.md`, `docs/RELEASE.md`, `CONTRIBUTING.md`.

Art: `icon.png` (48x48), `meta/banner.png` (256x128) and `meta/logo.png`
(README) are drawn by `tools/make_art.py` (Pillow, Playwright, the Fredoka
font passed with `--font`); `meta/banner.wav` by `tools/make_banner.py`. The
PNGs are committed so CI needs neither tool. Artwork must stay original: no
Nintendo, Sonos or other third-party characters, logos or art.

## Releasing

1. Bump `VERSION` in the Makefile and write `release-notes/v<version>.md`.
2. Push tag `v<version>`; CI creates a **draft** release with the assets.
3. Review the draft (`docs/RELEASE.md` checklist) and publish it by hand.

Keep the CIA asset named exactly **`sonnis.cia`** in every release and test
pre-release. The
README's QR code (`meta/install-qr.png`, made by `tools/make_qr.py`) and
app-store listings use the `releases/latest/download/sonnis.cia` link, which
breaks if the name changes. Keep `.3dsx` and `.cia` as separate assets too.

Third-party catalogues that list the app may require AI-assisted development
to be declared; this project's commits carry AI co-author trailers.

## Rules

Architecture and behaviour

- The UI thread never touches the network; all speaker I/O is on the worker
  (`controller.c`). Keep it that way.
- Do not change the hardware networking workarounds in `sonos_http.c` and
  `sonos_discovery.c` (second `connect()`, ARP warm-up, no SSDP `bind()`,
  timeouts) without testing on a console.
- Keep it fast on an original 2DS (268 MHz, 64 MB). No new heavyweight
  dependencies; no rewrites without a demonstrated reason.
- `settings.ini` must stay backward compatible: never rename or repurpose a
  key, ignore unknown keys, clamp values on load.
- One app, one build: the explicit "Prince of Darkness" vocabulary is an
  opt-in setting. Default mode must contain no profanity anywhere (UI, logs,
  docs). All explicit strings live in the table in `source/ozzy.c` and
  nowhere else; `make test` enforces this.
- Never claim a console model works unless it was tested on that model.
- Never claim a fix without a test or other evidence.

Security

- Treat all network and file input as untrusted: bound every copy, check
  lengths, cap allocations. Parsing code must be host-testable and covered by
  `tests/`.
- Dev-only endpoints stay behind `#ifdef SONNIS_DEV` and out of every release
  artifact; `tools/verify_release.py` must keep passing (and must keep
  failing on a dev build: add a marker for any new dev-only feature). In dev
  builds they stay off until armed on the console and need the session
  token; keep both.
- The log server must never block on a client: bounded head size and
  deadline, non-blocking sockets, every wait checks the stop flag, and a
  thread that did not join is never freed. `tests/test_logserver.c` covers
  this.
- Never log query strings or other track/account identifiers.
- Create every file with `file_open_private()` (`source/file_util.h`, mode
  0600) and folders with mode 0700. The SD card (FAT) ignores permissions,
  so keep what is written there minimal; the modes matter for host builds
  and code scanning.
- Fix code-scanning findings rather than dismissing them.

Repository hygiene (the repository is public)

- Never commit secrets, tokens, keys or `.env` files.
- Never commit personal details: names, e-mail addresses, real IP or MAC
  addresses, device IDs, home or network details.
- Never commit build-machine paths, real logs, real settings files, crash
  dumps or screenshots from real systems. Use made-up values in examples
  (`192.0.2.x`, `example.com`).
- Never add copyrighted audio, artwork or fonts.
- This project stands alone: do not mention or compare it with other
  projects by the same author.

CI

- Least-privilege workflow permissions; every action pinned to a full commit
  SHA; toolchain container pinned by digest; `tools/get_ctr_tools.sh` keeps
  verifying the commits it builds.

Keep `README.md`, `ARCHITECTURE.md`, `SECURITY.md` and this file current when
the code changes. Review the whole diff against these rules before pushing.
