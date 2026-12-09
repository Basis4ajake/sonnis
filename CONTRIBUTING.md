# Contributing to Sonnis

Thanks for helping. Bug reports, hardware reports from consoles other than
the original 2DS, and small focused pull requests are all welcome.

## Ground rules

- **Keep it working on an original 2DS** (268 MHz, 64 MB). No heavyweight
  dependencies, no rewrites without a demonstrated reason.
- **The UI thread never touches the network.** All speaker I/O runs on the
  worker (`source/controller.c`). See [ARCHITECTURE.md](ARCHITECTURE.md).
- **Don't change the hardware networking workarounds** in `sonos_http.c` and
  `sonos_discovery.c` (second `connect()`, ARP warm-up, no SSDP `bind()`,
  the timeouts) unless you can test the change on a console.
- **`settings.ini` stays backward compatible:** never rename or repurpose a
  key, ignore unknown keys, clamp values on load.
- **Treat network and file input as untrusted:** bound every copy, check
  lengths, cap allocations. Parsing code goes in files without socket or 3DS
  calls (like `http_parse.c`) and gets tests in `tests/`.
- **Default wording stays clean.** The explicit "Prince of Darkness"
  vocabulary is opt-in, and every explicit string lives in the table in
  `source/ozzy.c` and nowhere else (code, comments, docs, commit messages).
  `make test` enforces this.
- **Don't claim untested hardware works**, and don't claim a fix without a
  test or other evidence.
- **The repository is public.** Never commit secrets, real IP or MAC
  addresses, speaker IDs, room names from your home, real logs, settings or
  crash dumps, or screenshots of your own setup. Use made-up values such as
  `192.0.2.10` and `example.com` in examples and tests.
- **No copyrighted audio, artwork or fonts.** Sound bites are user-supplied
  and never part of the repository.

## Building

You need devkitPro with devkitARM and libctru (citro2d and citro3d come with
it). The easiest way is the same Docker image CI uses (pinned by digest in
`.github/workflows/build.yml`):

```sh
docker run --rm -u $(id -u):$(id -g) -v "$PWD":/src -w /src devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5 make
```

| Command | Output |
|---|---|
| `make` | `sonnis.3dsx` (release build) |
| `make DEV=1` | `sonnis-dev.3dsx` (dev build, see below; never publish) |
| `make DEV=1 SOUND=1` | dev build with the optional sound-bite code |
| `sh tools/get_ctr_tools.sh` | builds `makerom` and `bannertool` into `tools/bin/` (once) |
| `make cia` | `sonnis.cia` |
| `make dist` | `dist/sonnis-<version>.zip` |
| `make verify-release` | checks the `.3dsx`, `.cia` and ZIP for dev-only code |
| `make clean` | removes build output (run it when toggling `SOUND=1`) |

## Testing

```sh
make test
```

runs the host test suite with your PC's compiler under AddressSanitizer and
UndefinedBehaviorSanitizer, plus the clean-language check. No devkitARM is
needed. [docs/TESTING.md](docs/TESTING.md) explains what is covered and how
to add tests.

Anything that touches networking, drawing, input or timing also needs a run
on a console; say in the pull request what you tested and on which model.
[docs/HARDWARE_TESTING.md](docs/HARDWARE_TESTING.md) has a checklist.

## Dev builds

`make DEV=1` adds two developer conveniences to the Network log screen's web
server (TCP 8080): uploading a new build over Wi-Fi, and downloading Luma3DS
crash dumps. They are for your own console on a network you trust:

1. Open **START → Network log** on the console and press **Y**. The bottom
   screen shows a one-time token.
2. Send it with each request:

   ```sh
   T=<token shown on the console>
   curl --limit-rate 60k -H "X-Sonnis-Token: $T" -T sonnis-dev.3dsx http://<console-ip>:8080/install
   curl -H "X-Sonnis-Token: $T" http://<console-ip>:8080/dumps
   curl -H "X-Sonnis-Token: $T" -O http://<console-ip>:8080/dump/<name>
   ```

   Keep the rate limit for uploads: at full Wi-Fi speed the SD card writes
   fall behind and the transfer stalls.

Five wrong tokens switch the endpoints off until you press Y again, and
leaving the screen forgets the token. Release builds do not contain this
code at all.

To try a build without installing it, use the Homebrew Launcher's netloader
(press **Y** in the launcher, then `3dslink -a <console-ip> sonnis-dev.3dsx`).
The netloader also saves a copy to `sdmc:/3ds/<file name>`; delete it when
you're done.

**Crash dumps** can only be decoded with the exact `sonnis.elf` /
`sonnis-dev.elf` that crashed: keep it outside the repository, then
`arm-none-eabi-addr2line -e sonnis-dev.elf -f -i <pc> <lr>`. Never commit
dumps or ELF files.

## Pull requests

- One topic per pull request; small, reviewable commits.
- Say what changed, why, which files, which tests you ran, and on which
  console (if any).
- `make test` and the release and dev builds must pass (CI runs them, plus
  the release-artifact check).
- Update `README.md`, `ARCHITECTURE.md`, `SECURITY.md` or `CLAUDE.md` when
  behaviour they describe changes.

## Reporting bugs and security problems

Use the issue templates. Before attaching `debug.log`, remove room names and
addresses. Security problems go through GitHub's private vulnerability
reporting, not public issues; see [SECURITY.md](SECURITY.md).
