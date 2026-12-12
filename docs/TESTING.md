# Testing Sonnis

Sonnis runs on a Nintendo 2DS/3DS, but most of what can go wrong in it can
be tested on an ordinary PC. This page explains what is tested automatically,
how to run it, and what still needs a console.

## Quick start

```sh
make test
```

That is all. It needs a C compiler (gcc or clang), `make` and a POSIX
system (Linux or macOS). **devkitARM is not needed.** It builds the real
files from `source/` with the PC's compiler, under AddressSanitizer and
UndefinedBehaviorSanitizer with `-Wall -Wextra -Werror`, runs them, and then
runs the clean-language check. A run takes about 30 seconds, most of it
waiting on deliberately slow fake clients.

Other targets, run from `tests/`:

| Command | What it does |
|---|---|
| `make` | Same as `make test` from the top level |
| `make CC=clang` | Same, with clang |
| `make SAN=` | Without sanitizers (faster, or for a debugger) |
| `make clean; make SAN=-fsanitize=thread run` | Under ThreadSanitizer (the log server, log file and fake-speaker tests use threads) |
| `make fuzz` | The parser fuzz loops 20 times longer, from a random seed |
| `make fuzz FUZZ_SEED=1234` | Replay a fuzz run that failed |
| `make fuzz FUZZ_SCALE=200` | An even longer fuzz run |
| `make language` | Only the clean-language check |
| `make clean` | Remove `tests/build/` |

CI runs `make test` with gcc and with clang on every push and pull request,
plus one ThreadSanitizer run and one `make fuzz` run (see
`.github/workflows/build.yml`).

## What the tests cover

| File | Code under test | What it checks |
|---|---|---|
| `test_xml.c` | `xml_util.c` | Finding elements and attributes, unescaping (named and numeric entities, surrogates, overflow, malformed references), escaping with overflow detection, UTF-8-safe truncation, cap 0, one-byte-before-buffer reads. Every prefix of a realistic SOAP document, plus random damage and pure noise. |
| `test_http.c` | `http_parse.c` | Header block end, strict `Content-Length` (signs, hex, junk, overflow, header only), early end of connection, chunked detection (whole tokens only) and decoding (hostile sizes, truncation, missing final chunk, extensions, trailers), status line shapes, URL parsing (ports, over-long hosts and paths, control characters), the request-line guard, log redaction of query strings, the SOAP retry policy and UPnP fault codes. Truncation and random-damage fuzz loops. |
| `test_ozzy.c` | `ozzy.c` | Off by default; the default mode returns every string untouched (every table row tried); the explicit mode applies the table and room decorations; switching back restores the default wording at once; whole-word room matching; fuzzing with random strings and buffer sizes in both modes. |
| `test_topology.c` | `sonos_topology.c` | Rooms, groups, invisible and satellite speakers, escaped names, coordinator changes, a coordinator missing from its group, unusable or hostile addresses, over-long attributes, the speaker cap. Truncation and damage fuzz loops. |
| `test_update_ver.c` | `update_ver.c` | The update check's release-tag extraction (truncated, oversized, non-version and hostile values; small output buffers) and version comparison (numeric not lexical, `-dev` suffix, malformed input). |
| `test_net.c` | `sonos_http.c`, `sonos_player.c`, `sonos_library.c`, `albumart.c`, `settings.c`, `netlog.c` | The real socket code against a scripted fake speaker on `127.0.0.1:1400`: complete, cut-off, read-to-close, chunked and cut-off chunked replies; a speaker that stalls; nobody listening; replies over the size cap; bad framing; CR/LF in request parts; retry of lost replies only for repeatable actions; UPnP 701 retry; out-of-range volume and time values; a browse reply stuffed with entries; oversized and bogus album art (per-side and total-pixel caps); an oversized history file; no track identifiers in the log; log rotation. |
| `test_logserver.c` | `logserver.c` (built twice: release and dev) | Release: the log is served read-only and upload/dump requests get 404. Dev: everything is refused until armed, then needs the session token; wrong tokens are slowed and lock the endpoints after five; token in the body does not count; strict upload framing; aborted uploads leave nothing behind; path traversal on dumps and sound uploads; only sound-bite names from the built-in list are accepted and saved under that spelling; a dump is served only if the dump folder lists that exact name. Both: oversized heads, trickling clients, silent clients and clients that never read cannot hold the server, a failing `poll()` does not spin the server thread (the test replaces `poll()` to make it fail), and stopping the server never frees a thread that is still running and reports whether it joined. |
| `check_language.sh` | the whole repository | No explicit word anywhere outside the vocabulary block in `source/ozzy.c`, and none in the default (left) column of that table. |

### How the host build works

`tests/shim/` stands in for the few libctru and citro2d calls the tested
files use (time, sleep, threads, locks, the random-number service, one
colour helper). It is only ever used by the tests. Files the code would
write to the SD card (`sdmc:/...`) land in a fresh directory under
`tests/build/`.

Every input is copied into a heap buffer of exactly its length, so reading
even one byte past the end is caught by AddressSanitizer. Leaks are failures
too.

### Ports

`test_net.c` needs `127.0.0.1:1400` free (the Sonos port is fixed in the
client), and `test_logserver.c` uses `18080` and `18081` instead of the
app's `8080`. If a test says it cannot bind or connect, something else on
the PC is using that port.

## Writing a test

- Put parsing and decision logic in a file without socket or 3DS calls
  (like `http_parse.c` or `sonos_topology.c`) so it can be tested directly.
- Use `t_dup()` from `test.h` for inputs, never a string literal or a stack
  buffer, so overruns are visible.
- Add malformed, truncated and oversized cases, not only the happy path.
- Fuzz loops use `t_rand()` and `t_iters()` so they are reproducible and can
  be scaled by `make fuzz`.
- Add the new file to `TESTS` in `tests/Makefile`.

## What still needs a console

The host tests cannot show any of the following. Before a release, run
through the checklist in [HARDWARE_TESTING.md](HARDWARE_TESTING.md) on real
hardware.

- SSDP discovery over Wi-Fi multicast and the subnet-scan fallback.
- The 3DS-specific networking workarounds in `sonos_http.c` and
  `sonos_discovery.c` (second `connect()`, ARP warm-up, no SSDP `bind()`,
  timeouts tuned for 2DS Wi-Fi).
- Sleep and wake (lid close), Wi-Fi drop and reconnect, a speaker being
  unplugged mid-request.
- Drawing, input, effects, frame rate and memory use on a 268 MHz,
  64 MB console.
- The real random-number service used for the dev token.
- Sound bites (DSP firmware).
- Installing the `.cia` and the `.3dsx`.
