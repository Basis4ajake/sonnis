# Sonnis engineering and security audit

Scope: every file tracked at commit `3344e5b` (v1.0.0 plus the CodeQL
workflow): all of `source/`, the Makefile, `.github/workflows/`, `tools/`,
`meta/`, the documentation, the release notes and the full git history
(15 commits, 139 objects).

Method: manual line-by-line review, a baseline release / dev / dev+sound build
with the same devkitARM image CI pins, string inspection of the resulting
binaries, and a `git log -p` search for secrets and personal data. Nothing in
this report was tested on a console; findings marked "confirmed" are confirmed
by code inspection (and later by host tests where a test exists), not by an
exploit on hardware.

File and line references are to commit `3344e5b`. The remediation column says
where each item ended up; see the commit history and `docs/TESTING.md` for the
evidence.

Severity scale: **High** = code execution or loss of control of the device,
**Medium** = crash, information disclosure or a reliability failure a remote
party can trigger, **Low** = hardening, needs an unusual precondition.

## 1. Summary

| # | Finding | Build | Severity | Status at audit |
|---|---|---|---|---|
| V1 | Unauthenticated app replacement over Wi-Fi (`PUT /install`) | dev | High | confirmed, by design |
| V2 | Unauthenticated crash-dump listing and download | dev | Medium | confirmed, by design |
| V3 | Log-server thread freed while it may still be running | all | Medium | confirmed |
| V4 | One slow or silent client stalls the log server indefinitely | all | Medium | confirmed |
| V5 | `debug.log` grows without bound and records request query strings | all | Medium (privacy) | confirmed |
| V6 | Truncated HTTP responses are accepted as complete | all | Medium (reliability) | confirmed |
| V7 | Album-art dimensions unchecked; integer overflow in the resampler | all | Low | potential |
| V8 | Speaker-supplied art URL reaches arbitrary host:port, CR/LF not rejected | all | Low | potential |
| V9 | Unbounded entry count in a browse response | all | Low | potential |
| V10 | `xml_attr` reads one byte before its buffer when the name matches at offset 0 | all | Low | potential (no current caller triggers it) |
| V11 | `xml_unescape` emits surrogate code points as invalid UTF-8 | all | Low | confirmed |
| V12 | `Transfer-Encoding` detection matches "chunked" in any later header | all | Low | confirmed |
| V13 | `Content-Length` parsed with `atol`, no validation | all | Low | confirmed |
| V14 | `read_tail` reads `SIZE_MAX` bytes if `ftell` fails | all | Low | potential |
| V15 | Signed overflow in `sonos_parse_time`; volume not clamped | all | Low | confirmed |
| V16 | `history.txt` loaded without a line-count cap | all | Low | potential |
| V17 | Network log and diagnostics pass through the vocabulary filter | all | Low (docs claim otherwise) | confirmed |
| C1 | No automated tests of any kind | - | High (process) | confirmed |
| C2 | Release check inspects only the `.3dsx`, not the `.cia` or the ZIP | CI | Medium | confirmed |
| C3 | Three first-party actions pinned by tag, not commit | CI | Low | confirmed |
| C4 | No dependency update monitoring | CI | Low | confirmed |
| D1 | No `SECURITY.md`, `CONTRIBUTING.md`, `CLAUDE.md`, issue templates or third-party notices | docs | Medium | confirmed |

No secret, token, private key, personal e-mail address, real device identifier
or real network address was found in the tree or in any historical commit.

## 2. Architecture assessment

The design is sound and should be kept as it is.

- **Two threads plus one optional thread.** The main thread draws and reads
  input; a worker owns every speaker socket; the log server gets its own
  thread only while the Network log screen is open. One `LightLock` guards one
  snapshot struct, and all network I/O happens with the lock released
  (`controller.c`). This is the right shape for a 268 MHz single-core device.
- **Every wait is bounded.** Connect (7 s), reply (8 s between packets), SSDP
  (2.5 s) and subnet scan (1.2 s per batch) all poll in 100-250 ms slices and
  check the abort flag (`sonos_http.c:125-132`, `:236-242`).
- **Hardware workarounds are documented at the point of use**: the second
  `connect()` instead of `SO_ERROR`, the ARP warm-up datagram, no `bind()` for
  SSDP, skipping `socExit()` when the worker did not stop. None of these
  should be touched without a console to test on.
- **Retry classification is explicit** (`sonos_http.c:334-343`, `:392-393`):
  only repeatable actions are retried after a timeout or I/O error, UPnP 701
  is retried for any action, connect failures are retried once unless the
  first attempt used the full timeout.
- **Parsing is deliberately minimal.** `xml_util.c` is not an XML parser; it
  finds flat elements in documents of a known shape. That is acceptable only
  because every copy is bounded and the input size is capped, both of which
  hold (see section 8).

Weaknesses:

- **Pure logic is welded to platform code.** Response parsing, chunk decoding
  and retry classification live inside functions that also call `socket()`
  and `osGetTime()`, so none of it could be tested off-device (C1).
- **`ui.c` is 1,993 lines** covering drawing primitives, six screens, three
  effect scenes and the easter eggs. It works and is internally consistent;
  splitting it would be a rewrite for looks and is not recommended.
- **The log server's lifetime is not robust** (V3, V4).
- **In-place mutation of response buffers** (`sonos_discovery.c:150-151`,
  `sonos_player.c:92-93`, `sonos_library.c:120-121`) is safe as written,
  because the buffer is private, NUL-terminated and unescaping only shrinks,
  but it depends on those three properties staying true.

Thread-safety notes (reviewed, no change needed): `g_settings` is written by
the UI thread and read by the worker without a lock; every field read by the
worker is a scalar or a fixed-size string that is only appended to, so the
worst case is one poll using a stale value. `fail_streak` and `art_loaded_uri`
are worker-only. `need_discover` and `running` are `volatile bool` flags set
by one thread and polled by the other.

## 3. Tests and CI assessment

- **Tests: none.** No unit tests, no host build, no sanitizer runs, no fuzzing.
  The only automated evidence of correctness is that three build variants
  compile and that CodeQL runs.
- **CI builds** release, CIA and dev variants on every push to `main` and
  every pull request, in a container pinned by digest
  (`build.yml:21`). Workflow permissions default to `contents: read`; only
  the tag-triggered release job gets `contents: write`, and it creates a
  *draft* release. This is good practice and should be preserved.
- **Release isolation check** (`build.yml:34-43`) greps `sonnis.3dsx` for
  `luma/dumps`, `/install` and `sonnis/sounds`. It does not look at the CIA
  or the ZIP (C2). The CIA cannot be checked with a plain grep at all: the RSF
  sets `EnableCompress: true` (`meta/sonnis.rsf`), so the code section is
  LZ-compressed and strings are not reliably visible.
- **CodeQL** runs `security-extended` on the release and dev+sound builds,
  pinned to a commit (`codeql.yml:29`, `:42`).
- **Action pinning.** `actions/checkout@v4`, `actions/upload-artifact@v4` and
  `actions/download-artifact@v4` are pinned by a movable tag (C3). They are
  first-party, so this is within the project's stated rule, but a commit pin
  costs nothing.
- **Version check.** The tag must equal the Makefile `VERSION`
  (`build.yml:23-30`). The User-Agent string hard-codes `Sonnis/1.0`
  (`sonos_http.c:207`) and the README hard-codes "Sonnis 1.0.0" in the
  easter-egg section; neither is checked.

## 4. Confirmed vulnerabilities

### V1 - Unauthenticated app replacement (dev builds) - High

`source/logserver.c:163-189`, `:91-142`. With a dev build and the Network log
screen open, any host that can reach TCP 8080 can `PUT /install` and overwrite
`sdmc:/3ds/sonnis/sonnis.3dsx`. The next launch runs the uploaded code with
the app's full SD-card access. The listener binds `INADDR_ANY` (`:240`) and
starts automatically when the screen opens (`ui.c:1676`); there is no token,
no confirmation and no indication on screen beyond a one-line notice.

The project already treats this as dev-only and compiles it out of release
builds (verified, section 9). The remaining risk is to developers on shared
networks.

### V2 - Unauthenticated crash-dump access (dev builds) - Medium

`source/logserver.c:196-224`. `GET /dumps` lists and `GET /dump/<name>`
returns Luma3DS ARM11 crash dumps. Dumps contain process memory, which for
this app includes speaker addresses, room names and track metadata, and for
*other* crashed titles whatever they held. `safe_name()` (`:83-89`) correctly
prevents path traversal.

### V3 - Log-server thread freed while running (all builds) - Medium

`source/logserver.c:270-277`:

```c
running = false;
threadJoin(thread, 2ULL * 1000000000ULL);
threadFree(thread);
```

The join result is ignored. If `serve()` has not returned within two seconds,
the thread's stack is freed underneath it. `serve()` can easily take longer
(V4). Leaving the Network log screen (B, START, SELECT, tapping Back) or
quitting the app triggers `logserver_stop()`, so a LAN host that opens a
connection and stalls can crash the app or corrupt its heap at the moment the
user leaves the screen. The same pattern was already recognised and handled
correctly for the worker thread (`controller.c:656-657`).

### V4 - Slow-client denial of service (all builds) - Medium

`source/logserver.c:151-157`: the header loop waits up to one second *per
`recv`* with no overall deadline, so a client sending one byte every 900 ms
holds the single-connection server for about seventeen minutes.
`send_all()` (`:29-36`) is a blocking send with no timeout; a client that
connects, requests the log and never reads blocks the thread until the TCP
stack gives up. Neither loop checks `running`. Besides making log sharing
unavailable, this is what turns V3 into a reliable crash.

### V5 - Unbounded log with request details (all builds) - Medium (privacy)

`source/netlog.c:39-41` appends every event to `sdmc:/3ds/sonnis/debug.log`
and never trims it. Lines include speaker IP addresses, room names
(`controller.c:549`) and full request paths (`sonos_http.c:216`, `:277`).
For album art the path is the speaker's `/getaa?...` proxy URL or a
third-party URL, whose query string identifies the track and can carry
service account identifiers. The log server returns the last 128 KB of this
file to any LAN host while the Network log screen is open, in release builds
too.

### V6 - Truncated responses accepted (all builds) - Medium (reliability)

`source/sonos_http.c:255`: when the peer closes the connection the response is
treated as complete, even if `Content-Length` announced more bytes than
arrived. A speaker that drops mid-response yields a short XML document; the
caller then reports "bad response" or silently shows partial data, and the
request is never retried even when it is safe to repeat.

### V11 - Surrogates decoded to invalid UTF-8 - Low

`source/xml_util.c:136`: `&#xD800;`-`&#xDFFF;` are accepted and written as
three-byte sequences that are not valid UTF-8. The text renderer tolerates
this today, but the output of an "unescape" function should always be valid.

### V12 - Chunked detection too broad - Low

`source/sonos_http.c:290-292`: for each header line that starts with
`Transfer-Encoding:` the code searches for "chunked" in *the rest of the
header block*, not in that line, and case-sensitively. A response with
`Transfer-Encoding: identity` followed by any header containing the word is
chunk-decoded and corrupted.

### V13 - `Content-Length` not validated - Low

`source/sonos_http.c:264-267`: `atol` accepts signs, leading spaces and
garbage and overflows silently. A negative value leaves `content_len`
negative, so the headers are re-scanned after every packet and the response
is read until close; nothing unsafe follows, but the intent is unclear and
the dev server repeats the pattern with `strtol` (`logserver.c:172`), where
it also searches the *body* bytes that arrived with the headers.

### V15 - Unchecked numbers from the speaker - Low

`source/sonos_player.c:56-61`: `h * 3600 + m * 60 + sec` overflows `int` for
large values (undefined behaviour). `:168` and `:205` store the reported
volume without clamping, and the UI draws the slider at `volume / 100`.

### V17 - Vocabulary filter applied to diagnostics - Low

`ARCHITECTURE.md` and `source/ozzy.c:13` state that diagnostics and the
network log bypass the vocabulary filter. They do not: both screens draw
through `text()` (`ui.c:1739`, `:1778`), so in the optional explicit mode room
names inside log lines are decorated and a log line can match a table rule.
The default mode is unaffected.

## 5. Potential vulnerabilities

These need a hostile or malfunctioning device on the LAN (or hostile track
metadata relayed by a speaker). None has a known exploit.

### V7 - Album-art dimensions - Low

`source/albumart.c:35-55`. stb_image is used with its default 16,777,216 px
per-side limit. `y * h / ART_SIZE` is computed in `int`; for `h` above about
8.4 million it overflows and the row pointer goes out of bounds. Reaching
that needs a successful 33 MB allocation, which a 64 MB console will normally
refuse, so this is theoretical there, but nothing in the code prevents it. A
merely large image (for example 3000 x 3000) costs 36 MB and can starve the
rest of the app.

### V8 - Art URL is attacker-chosen - Low

`source/albumart.c:20-29`, `source/sonos_http.c:315-328`. An absolute
`albumArtURI` makes the console open a TCP connection to any dotted-quad
host and any port (the port is not range-checked: `atoi` then `htons`) and
send a GET whose path is copied verbatim into the request line
(`sonos_http.c:203-210`). XML text may contain CR and LF, so the metadata
author controls extra request lines. The response is only ever fed to the
image decoder, so this is a blind request, limited to plain HTTP and to
addresses reachable from the console.

### V9 - Browse entry count - Low

`source/sonos_library.c:125-133`. Each `<item>` or `<container>` costs about
870 bytes of list storage. A 512 KB response made of empty elements asks for
tens of megabytes. Allocation failure is handled, but exhausting the heap on
a console is not a state the rest of the app is designed for.

### V10 - `xml_attr` look-behind - Low

`source/xml_util.c:95` tests `p[-1]` without checking `p > open_tag`. Every
current caller passes a pointer to `<`, so the name can never match at offset
zero; a future caller passing a bare attribute list would read one byte
before the buffer.

### V14 - `read_tail` with a failing `ftell` - Low

`source/logserver.c:56-70`. If `ftell` returns -1 the function allocates one
byte and asks `fread` for `SIZE_MAX`.

### V16 - History file - Low

`source/settings.c:162-188` loads every line of `history.txt`; the 15-entry
limit is applied only when writing. The file is local, so this matters only
for a hand-edited or corrupted card.

### Other observations (no action required)

- **SSDP and SOAP are unauthenticated by design.** Any LAN host can answer
  discovery and feed the app XML. The app's safety therefore rests on the
  parsers being memory-safe, which is the property the test suite targets.
- `xml_find` builds the closing tag in a 72-byte buffer (`xml_util.c:60-61`);
  all tags used are short literals.
- `xml_get` and `xml_attr` write `out[0]` without checking `cap`; no caller
  passes zero.
- `dechunk` (`sonos_http.c:173-191`) clamps the chunk size to the bytes that
  remain. The earlier pointer-wrap bug was fixed in `881e168`; no further
  memory-safety problem was found, and it is now fuzzed.
- `receive_upload` (`logserver.c:96-142`) writes to `<dest>.part` and renames
  on success; size is capped at 8 MB. Correct as written.

## 6. Privacy

What the app stores, all under `sdmc:/3ds/sonnis/` and all in plain text
(FAT has no file permissions, so "owner-only" cannot be enforced on the SD
card):

| File | Contents | Leaves the device? |
|---|---|---|
| `settings.ini` | Last room and pinned room IDs (`RINCON_<MAC>01400`, i.e. the speaker's MAC address), saved speaker IPs, look and behaviour | No |
| `history.txt` | Up to 15 played items: title, artist/album, playback URI, DIDL metadata (may include service account serials) | No |
| `debug.log` | Connection errors with speaker IPs, room names, request paths, diagnostics output including the console's IP | Yes, over HTTP while the Network log screen is open (V5) |

The app sends nothing to the internet. It talks only to addresses on the
local /24, to hosts named by speaker metadata (V8) and to the SSDP multicast
group. There is no telemetry and no update check.

*Later change (1.1.0):* a user-triggered **Check for updates** was added. It
makes one HTTPS request to GitHub's release API (libcurl and mbedTLS, certificates
checked) and reads only a version tag; see SECURITY.md.

Crash dumps are written by Luma3DS, not by Sonnis; a dev build can serve
them (V2).

Anyone filing a bug report should be told to review `debug.log` before
attaching it, since it names their rooms and LAN addresses.

## 7. Supply chain

| Component | Source | Pinning | Assessment |
|---|---|---|---|
| devkitARM, libctru, citro2d/3d | `devkitpro/devkitarm` container | sha256 digest | Good. Bumping it is a deliberate act. |
| makerom | `3DSGuy/Project_CTR` | commit `e8f5f529...`, built from source, hash checked after fetch | Good. Must be preserved. |
| bannertool | `carstene1ns/3ds-bannertool` | commit `da573b13...`, same treatment | Good. |
| stb_image | vendored `source/third_party/stb_image.h`, header says v2.34 | vendored copy | Only the JPEG and PNG decoders are compiled. The header itself recommends a hardened decoder where security matters; inputs here are size-capped to 2 MB. Provenance of the vendored copy (upstream commit) is not recorded. |
| `actions/checkout`, `upload-artifact`, `download-artifact` | GitHub | tag `v4` | First-party; pin to commits (C3). |
| `github/codeql-action` | GitHub | commit | Good. |
| GitHub-hosted runner | `ubuntu-latest` | floating | Acceptable: all compilation happens inside the pinned container. |

There is no dependency-update automation (C4), no build provenance
attestation and no published checksums for release assets.

## 8. Existing protections

Verified present and worth keeping:

- Bounded copies everywhere via `str_copy` / `str_copy_n`, which also avoid
  cutting a UTF-8 sequence in half (`xml_util.c:7-28`).
- Response size caps: 512 KB for SOAP, 2 MB for art, 64 KB for diagnostics
  (`sonos_http.c:246-252` and the callers).
- Hard timeouts and an abort flag on every network wait.
- `xml_get` unescapes into a private copy before truncating, so truncation
  can never leave half an entity (`xml_util.c:75-84`).
- `xml_escape` reports overflow instead of truncating (`xml_util.c:157`), and
  `build_uri_args` sizes its buffer for the worst case (`sonos_player.c:222`).
- Settings values are clamped on load; unknown keys are ignored
  (`settings.c:52-82`).
- Upload names are restricted to `[A-Za-z0-9._-]` without `..`
  (`logserver.c:83-89`); uploads land in a `.part` file first.
- Dev endpoints and the sound code are removed by the preprocessor, not by a
  runtime switch (`logserver.c:38`, `:80`, `:164`, `:191`; `sound.h`).
- `make cia` and `make dist` refuse to run with `DEV=1` (Makefile).
- CI: least-privilege token, digest-pinned container, draft-only releases,
  tag/version consistency check, CodeQL.
- The explicit vocabulary is opt-in and is applied at draw time only, so
  switching it off takes effect on the next frame and nothing explicit is
  persisted or logged.

## 9. Release artifact isolation (verified)

A baseline build of `3344e5b` with the pinned toolchain gives:

| Check | `sonnis.elf` / `sonnis.3dsx` (release) | `sonnis-dev.3dsx` |
|---|---|---|
| `luma/dumps` | absent | present |
| `/install` | absent | present |
| `sonnis/sounds` | absent | absent unless `SOUND=1` |

So the claim "release builds leave the upload and crash-dump endpoints out"
is true for the `.3dsx`. It was **not** verified by CI for the `.cia` or for
the copy inside the ZIP, and the CIA's compressed code section makes a plain
grep meaningless there (C2).

The release binary necessarily contains the optional explicit vocabulary
strings: the project ships one app with a setting, not two builds. They are
never displayed, spoken or logged unless the user turns the setting on.

## 10. Personality and language

- Default mode: every string literal outside the vocabulary table was
  reviewed; none contains profanity. Toasts, logs and diagnostics are
  produced in clean language and only rewritten at draw time.
- The explicit mode is off by default (`settings.c:16-25` zeroes it), is
  labelled "Explicit language" when on (`ui.c:1543`), and `g_ozzy` is
  refreshed from the setting every frame (`ui.c:1868`), so turning it off
  restores clean text immediately. Room-name decoration is inside the same
  gate (`ozzy.c:161`).
- One table entry uses a British slang word for a cigarette that reads as a
  slur elsewhere (`ozzy.c:17`). Recommended: replace the word.
- `source/ozzy.h` repeats an expletive in a code comment. Harmless, but it is
  the only one outside the table and makes an automated scan noisier.
- The README quotes the explicit room prefix verbatim in its feature list.
  Recommended: move it to a short, clearly marked section without the quote.
- The feature, its setting key (`ozzy`), source files and several user-facing
  strings ("Ozzy sound bites", "Ozzy mode") use a real performer's stage
  name. See section 11.

## 11. Licensing and third-party rights

| Item | Status |
|---|---|
| Project code | MIT (`LICENSE`). |
| `stb_image.h` | Dual public domain / MIT; the licence text is at the end of the file. A notice file should say so. |
| System font | Loaded from the console at run time; not redistributed. |
| Inter font | Optional, **not** in the repository and not built by default. If ever bundled, it is SIL OFL 1.1 and its licence must ship with it (`tools/make_fonts.sh` already copies it). |
| `icon.png`, effect artwork | Effects are drawn in code. At audit time the repository recorded no source for `icon.png`; it has since been replaced by original artwork drawn by `tools/make_art.py` (v1.0.1). |
| `meta/banner.png` | Since v1.0.1, original artwork drawn by `tools/make_art.py` and lettered in Fredoka (SIL OFL 1.1; the font is not committed or shipped). |
| `meta/banner.wav` | Synthesised by the same script (two sine tones). No third-party recording. |
| Sound bites | **No audio clips are in the repository or in any commit.** The feature loads user-supplied WAV files and is off by default. Recordings of a real performer's voice would be copyrighted and must never be added. |
| Names and trademarks | "Sonos" is a trademark of Sonos, Inc.; "Nintendo 2DS/3DS" of Nintendo. The README carries a non-affiliation statement for Sonos; none for Nintendo. Artist and band names are used to select an animation and in feature names. Using a living or deceased performer's name and nickname as a *feature name* is a publicity-rights question the owner should decide on; this audit does not assert that it is cleared. |
| CIA format | At the time of the audit the RSF derived from another homebrew project's template and credited it. It has since been rewritten from makerom's own (MIT) documentation, with the same title ID. The CIA is built with public test keys and no encryption, as is standard for homebrew. |

## 12. Documentation issues

- No `SECURITY.md`, `CONTRIBUTING.md`, `CLAUDE.md`, third-party notices,
  issue templates, testing guide, hardware matrix or release procedure (D1).
- `ARCHITECTURE.md` says diagnostics and the log skip the vocabulary filter
  (false, V17) and has no note that the log server is reachable by any LAN
  host.
- The README mixes user and developer material, puts "Installing" after two
  feature tables, has no supported-hardware table, no known-limitations or
  upgrade section, and says "It should work on any 3DS-family console",
  which is an untested claim.
- The README and the on-screen keyboard hint used `192.168.1.x` example
  addresses; they now use the documentation range `192.0.2.x`.
- The dev-build section correctly warns that uploads are unauthenticated.
- `release-notes/v1.0.0.md` is accurate for v1.0.0.

## 13. Missing release requirements

- A repeatable, written release procedure and a security checklist.
- Verification of all three artifacts, not one.
- Tests gating the release job.
- Checksums for the published files.
- Hardware validation beyond the original 2DS (cannot be done without the
  hardware; needs external testers).

## 14. Prioritised remediation plan

1. **Tests first.** Split the pure HTTP and SOAP logic out of the socket
   code so it compiles on a PC; add a host test suite with AddressSanitizer
   and UndefinedBehaviorSanitizer and a deterministic fuzz loop (C1).
2. **Log server lifetime**: overall request deadline, send timeouts, honour
   the stop flag, never free a thread that did not join (V3, V4, V14).
3. **Dev endpoints**: explicit arming on the console, a per-session random
   token, strict `Content-Length`, lockout after repeated bad tokens (V1, V2,
   V13).
4. **Log minimisation**: drop query strings, rotate the file (V5).
5. **HTTP client**: reject short bodies, strict `Content-Length`, exact
   chunked detection, reject control characters in the request line, range
   check ports (V6, V8, V12, V13).
6. **Parsers and decoders**: fix the look-behind, reject surrogates, cap
   image dimensions, cap browse entries and history lines, clamp numbers
   (V7, V9, V10, V11, V15, V16).
7. **Personality**: bypass the filter for log and diagnostics, replace the
   one slur-adjacent word, add an automated clean-language scan (V17, s.10).
8. **CI**: pin actions by commit, add the host test job, verify `.3dsx`,
   `.cia` (decompressed) and the ZIP, add Dependabot, publish checksums
   (C2-C4).
9. **Documentation**: everything in D1, a user-first README, hardware matrix
   that claims only what was tested.

Not planned, with reasons:

- **Authentication on the release build's read-only log.** It would remove
  the "open this URL in a browser" convenience the feature exists for. The
  exposure is reduced instead (items 2 and 4) and documented.
- **TLS, DNS, a real XML parser, a different image decoder.** Each is a new
  heavyweight dependency or a rewrite with no demonstrated need.
- **Renaming the `ozzy` setting key or source files.** The key is part of the
  on-disk settings format; renaming it would break existing users.

## 15. Remediation status

Each item below was fixed with a regression test or other evidence, named
in the commit. Nothing here was re-tested on a console; see "Still open".

| # | Fix | Commit | Evidence |
|---|---|---|---|
| V1 | Dev endpoints off until armed on the console; per-session random token; lockout after 5 wrong tokens; token only from the request head | `c7747cc`, `360c0ad` | `tests/test_logserver.c` (dev) |
| V2 | Same token and arming for crash-dump listing and download | `c7747cc` | `tests/test_logserver.c` (dev) |
| V3 | Never free a thread that did not join; atomic shared flags | `c7747cc`, `93f2810` | `test_logserver.c` stop-while-held (the shim aborts on such a free); ThreadSanitizer run |
| V4 | 3 s head deadline, 1 KB head cap, non-blocking sockets, 5 s stall limit, stop flag checked every 200 ms | `c7747cc` | `test_logserver.c` hostile clients |
| V5 | Query strings removed from logged paths; `debug.log` rotated at 256 KB | `9bf577d`, `4da0aeb` | `tests/test_net.c` log redaction and rotation |
| V6 | Short body, close before headers, or a chunked body without its final 0-size chunk = dropped connection (retried when safe). The chunked case was missed at first and fixed later | `9bf577d`, `31fd321`; chunked: "Treat a chunked reply without its final chunk as dropped" | `test_http.c` (dechunk and finish cases), `test_net.c` (cut-off chunked reply, SOAP retry) |
| V7 | Album art limited to 4096 px per side and 2048 x 2048 pixels in all, checked from the header before decoding (the pixel cap came later) | `31fd321`; pixel cap: "Cap album art at 2048 x 2048 pixels before decoding" | `test_net.c` oversized PNG, generated 2048 x 2048 / 2049 x 2048 / 4096 x 1100 PNGs |
| V8 | Control characters rejected in method, path and host; port range checked | `9bf577d` | `test_http.c`, `test_net.c`, `test_topology.c` |
| V9 | Browse takes at most the requested number of entries | `31fd321` | `test_net.c` stuffed browse reply |
| V10 | `xml_attr` look-behind bounded | `257c7df` | `test_xml.c` |
| V11 | Surrogates decode to U+FFFD; numeric references parsed digit by digit | `257c7df` | `test_xml.c` |
| V12 | Chunked detected only on a `Transfer-Encoding` line, and only as a whole comma-separated coding (the token match came later) | `9bf577d`; token match: "Match chunked as a whole token; reject over-long URL paths" | `test_http.c` |
| V13 | Strict decimal `Content-Length` in the client and the log server | `9bf577d`, `c7747cc` | `test_http.c`, `test_logserver.c` |
| V14 | `read_tail` refuses a failed `ftell` | `c7747cc` | code review (no portable way to make `ftell` fail in a test) |
| V15 | Time fields capped, volume clamped | `31fd321` | `test_net.c` |
| V16 | History load capped at 15 entries | `31fd321` | `test_net.c` |
| V17 | Network log and diagnostics drawn without the vocabulary filter | `3797db9` | code review; `test_ozzy.c` covers the filter itself |
| C1 | Host test suite: unit, fake speaker, log server, vocabulary, fuzz; ASan/UBSan, TSan, clang | `257c7df` onwards | `make test`, `docs/TESTING.md` |
| C2 | `tools/verify_release.py` checks `.3dsx`, decompressed `.cia` code and ZIP; dev build as negative control | `f3bb09b`, `796b00f`, `bab4bd1` | run on real release and dev artifacts; `tests/test_verify_release.py` |
| C3 | Every action pinned to a commit SHA | `796b00f` | workflow files |
| C4 | Dependabot for GitHub Actions | `796b00f` | `.github/dependabot.yml` |
| D1 | `CONTRIBUTING.md`, `THIRD_PARTY_NOTICES.md`, testing, hardware and release docs, issue templates | `796b00f`, `c60d0aa` | files |
| s.10 | Slur-adjacent table word replaced; expletive removed from a comment and the README; clean-language check | `3797db9` | `tests/check_language.sh` |

### Still open

- **Console testing.** Every change above was tested on a PC only (host
  tests plus release, dev and CIA builds with the pinned toolchain). The
  log-server and HTTP changes in particular need a run on a 2DS before a
  release (`docs/HARDWARE_TESTING.md`).
- **Owner decisions:** resolved. `icon.png` was replaced with original artwork
  drawn by `tools/make_art.py`; the CIA build settings were rewritten; real
  performer names stay as a deliberate choice by the owner; newlib's
  licence notices will ship with releases (the text is still to be added,
  see `THIRD_PARTY_NOTICES.md`).
- **CI not yet run** with the new workflow; the first push will show
  whether the host-test jobs run as written on GitHub's runners.
- Build provenance attestations and reproducible-build checks (see
  `docs/RELEASE.md`).
