# Hardware testing

Sonnis has been tested on **one model: the original Nintendo 2DS**. The host
test suite (`make test`, see [TESTING.md](TESTING.md)) covers the parsers and
much of the networking logic, but not the console itself. This page lists
what is known, what differs between models, and a checklist anyone with a
console can run.

## Matrix

| Model | Status | Tested version | Notes |
|---|---|---|---|
| Nintendo 2DS (original) | **Tested** | 1.0.0 | Reference hardware for timeouts and performance. 1.1.0 must be re-checked before release (docs/RELEASE.md). |
| New Nintendo 2DS XL | Needs external validation | — | |
| Nintendo 3DS (original) | Needs external validation | — | |
| Nintendo 3DS XL | Needs external validation | — | |
| New Nintendo 3DS | Needs external validation | — | |
| New Nintendo 3DS XL | Needs external validation | — | |

A model moves to **Tested** only after a complete checklist run (below) on
that model, reported in a *Hardware report* issue. Update this table and the
one in the README together.

## What differs between models, and why it might matter

| Area | Difference | What could happen in Sonnis |
|---|---|---|
| CPU | Original models: 268 MHz. "New" models: 804 MHz plus L2 cache, which Sonnis turns on (`osSetSpeedupEnable`, `CpuSpeed: 804MHz` in the CIA settings). | New models should be faster; effects and vinyl rotation are tuned for 268 MHz. |
| Memory | Sonnis runs in the 64 MB application mode on every model (CIA: `SystemMode: 64MB`, `SystemModeExt: Legacy`). | Same limits everywhere; the extra memory of New models is not used. |
| Wi-Fi | All models: 2.4 GHz 802.11b/g, WPA2 at most. The same socket service, but different Wi-Fi modules and firmware between generations. | The timeouts, ARP warm-up and second `connect()` were tuned on a 2DS. Another module may behave differently: slower or faster connects, different `poll()` flags, multicast (SSDP) reliability. |
| Display | Top screen 400×240 on every model; 3D models have a parallax layer Sonnis does not use (2D only). XL models have larger, lower-density panels. | Layout is the same; text may look softer on XL panels. 3D slider position should make no difference. |
| Sleep | 2DS: sleep switch. Clamshell models: closing the lid. 2DS XL: lid. | Sonnis reconnects on wake (`ctrl_on_wake`). The trigger differs; the code path is the same. |
| Buttons | New models add ZL/ZR and a C-stick; the original 2DS and 3DS have neither. | Sonnis only uses buttons every model has (A/B/X/Y, D-pad, circle pad, L/R, START/SELECT, touch). ZL/ZR/C-stick should do nothing. |
| Audio | Same DSP. | Only matters for `SOUND=1` dev builds. |
| Homebrew entry | Same Luma3DS + Homebrew Launcher on all models. | No difference expected. |

## Installing a test build by QR code

Test builds are installed the same way as releases: FBI → **Remote Install
→ Scan QR Code**.

- **Public test pre-release.** Pushing a tag `test-<short-commit>` (for
  example `test-f272657`) makes CI build, check and publish a GitHub
  *pre-release* with `sonnis.cia`. Its link is
  `https://github.com/Basis4ajake/sonnis/releases/download/<tag>/sonnis.cia`;
  make a QR code for it with
  `python3 tools/make_qr.py --url <link> --out test-qr.png` and scan it.
  Pre-releases are never "latest", so the README's QR code still installs
  the newest regular release. Delete old test pre-releases (and their tags)
  once they are no longer needed.
- **A build on your own computer.** Run
  `python3 tools/serve_test.py sonnis.cia` on a computer on the same Wi-Fi
  as the console. It shows a QR code; scan it with FBI. The server stops
  after the download, or after ten minutes. Nothing is uploaded anywhere.

Installing a test CIA replaces the installed Sonnis; settings are kept.
Reinstall the latest release the same way afterwards if you want to go back.

## Tester checklist

Use the latest release (`sonnis.3dsx` through the Homebrew Launcher, or
`sonnis.cia`). Note which one you used. Write down what happened at each
step; "works" or "doesn't" is fine, details help.

**Setup**

- [ ] Console model, system version, Luma3DS version.
- [ ] Sonnis version (Settings, the "Sonnis" row) and `.3dsx` or `.cia`.
- [ ] `.cia` only: installing it over an earlier `.cia` replaces that copy
      (one Sonnis icon on the Home Menu, settings kept).
- [ ] Wi-Fi: router or mesh brand if you know it; is the console on the same
      network as the speakers?
- [ ] Number of Sonos rooms (no names needed).

**Discovery and rooms**

- [ ] First launch finds the speakers. Roughly how long did it take?
- [ ] The room list shows every room; grouped rooms show as grouped.
- [ ] Rooms → Refresh works.
- [ ] (Optional) With multicast blocked or SSDP failing, the subnet scan
      ("Scanning network…") finds a speaker.
- [ ] (Optional) Settings → Add speaker IP… works with a speaker's IP.

**Playback**

- [ ] Play / pause, next, previous respond within about a second.
- [ ] Volume with L/R and the slider; mute.
- [ ] Shuffle and repeat on a queue; "not available" on a radio station.
- [ ] Title, artist and album art appear and update when the track changes.
- [ ] Join a room to a group, then leave it again.

**Browsing**

- [ ] Favorites, Playlists, Queue, the music library and Radio open and play.
- [ ] Recently Played lists what you started from the console.

**Robustness**

- [ ] Sleep the console for a minute (lid / sleep switch), wake it: Sonnis
      reconnects by itself within a few seconds.
- [ ] Turn a speaker off while it is selected: Sonnis says it is unreachable
      and recovers when the speaker is back.
- [ ] Turn the router's Wi-Fi off and on (or walk out of range): Sonnis
      recovers.
- [ ] Use the app for 15 minutes: no slowdown, no crash.
- [ ] Quit (Settings → Quit Sonnis, pressed twice) and relaunch: settings
      and the last room are kept.

**Display and input**

- [ ] Text is readable on both screens; nothing is cut off.
- [ ] Touch: buttons, slider, list scrolling.
- [ ] Animations are smooth (a theme such as Deadhead, the vinyl art).
- [ ] New models: ZL/ZR and the C-stick do nothing unexpected.

**Tools**

- [ ] START → Network diagnostics completes.
- [ ] START → Network log: the bottom screen shows an address; it opens in
      a PC browser on the same Wi-Fi. Leaving the screen stops it.

**Report it**

Open a [Hardware report](https://github.com/Basis4ajake/sonnis/issues/new?template=hardware_report.yml)
with the results. If something failed, attach `sdmc:/3ds/sonnis/debug.log`
**after removing room names and IP addresses**.

## Screenshots

Screenshots in the documentation must not show a real home: no real room
names, speaker names, IP addresses, network names or personal music
libraries. Rename rooms to generic names ("Living Room", "Kitchen") or use
a test setup, and check both screens before publishing. Rosalina's
screenshot feature (L + Down + SELECT, then the screenshot option) saves to
the SD card; review the images on a PC before sharing them.
