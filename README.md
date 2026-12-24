<p align="center"><img src="meta/logo.png" alt="Sonnis logo: a red S wearing headphones, with the word Sonnis in colourful letters" width="512"></p>

# Sonnis: a Sonos remote for Nintendo 2DS / 3DS

Sonnis is a homebrew app that controls Sonos speakers over your local Wi-Fi.
It uses the speakers' own UPnP/SOAP interface on port 1400, so it needs no
account, no cloud and no phone. The top screen shows what's playing and the
touch screen has the controls.

Sonnis is a hobby project. Sonos is a trademark of Sonos, Inc. Nintendo 2DS
and 3DS are trademarks of Nintendo. Sonnis is not affiliated with or
endorsed by either.

- [Supported hardware](#supported-hardware)
- [Installing](#installing) · [Updating](#updating) · [Uninstalling](#uninstalling)
- [Controls](#controls) · [Features](#features) · [Known limitations](#known-limitations)
- [Safety and privacy](#safety-and-privacy)
- [Network setup & troubleshooting](#network-setup--troubleshooting)
- [Reporting a problem](#reporting-a-problem)
- [Personality and easter eggs](#personality-and-easter-eggs)
- [For developers](#for-developers)

## Supported hardware

| Console | Status |
|---|---|
| Nintendo 2DS (original) | **Tested** (1.0.0; 1.1.0 spot-checked) |
| New Nintendo 2DS XL | Needs external validation |
| Nintendo 3DS (original) | Needs external validation |
| Nintendo 3DS XL | Needs external validation |
| New Nintendo 3DS | Needs external validation |
| New Nintendo 3DS XL | Needs external validation |

Only the original 2DS has been tested. The other models run the same
software and are expected to behave alike, but that has not been confirmed
on real hardware yet. If you try one, please send a
[hardware report](https://github.com/Basis4ajake/sonnis/issues/new?template=hardware_report.yml), whether it
works or not; [docs/HARDWARE_TESTING.md](docs/HARDWARE_TESTING.md) has a short
checklist.

## Installing

No compiling needed.

**Before you start**

- **Your console must be able to run homebrew** (Luma3DS custom firmware and
  the Homebrew Launcher). If it can't yet, follow the community guide at
  [3ds.hacks.guide](https://3ds.hacks.guide). Sonnis doesn't change your
  system; it's a regular homebrew app you can delete at any time.
- **Same Wi-Fi as your speakers.** No Sonos account, cloud or phone is needed,
  and your speakers' setup isn't changed.

**Quickest: scan the QR code with FBI**

<img src="meta/install-qr.png" alt="QR code linking to the latest sonnis.cia" width="180" align="right">

If you have [FBI](https://github.com/lifehackerhansol/FBI) installed, you
don't need a PC or to take out the SD card:

1. Connect the console to Wi-Fi.
2. Open **FBI → Remote Install → Scan QR Code**.
3. Point the camera at this code and confirm the install.

Sonnis appears on the Home Menu. The code always fetches the newest release.

**Option A: Homebrew Launcher (most people)**

1. Download `sonnis-<version>.zip` from the
   [latest release](https://github.com/Basis4ajake/sonnis/releases/latest).
2. Extract it to the **root of your SD card**. It puts the app at
   `sdmc:/3ds/sonnis/sonnis.3dsx`.
3. Put the SD card back, open the **Homebrew Launcher** and pick **Sonnis**.

**Option B: Home Menu icon**

1. Download `sonnis.cia` from the same release.
2. Install it with a CIA installer such as
   [FBI](https://github.com/lifehackerhansol/FBI).
3. Start Sonnis from the Home Menu.

Both are the same app and share their settings. To check a download, compare
it with `SHA256SUMS.txt` from the release page.

**First launch.** Make sure the console is on the same Wi-Fi network as your
Sonos system (System Settings → Internet Settings). Sonnis searches for
speakers, which usually takes a few seconds. If none are found, see
[Network setup & troubleshooting](#network-setup--troubleshooting).

## Updating

**Is there a new version?** Open **START → Settings → Check for updates**.
Sonnis asks GitHub for the latest release and shows "Up to date" or the new
version number. It only checks when you ask, and it doesn't download or
install anything itself. If it says "Failed", check Wi-Fi and that the
console's date is right. (1.0.1 and older don't have this button.)

- **Homebrew Launcher:** extract the newer ZIP over the old one, replacing
  `sonnis.3dsx`.
- **CIA:** scan the [QR code](#installing) again with FBI, or install the
  newer `sonnis.cia` over the old one.

Your settings, pinned rooms, saved speaker addresses and play history are
kept: newer versions read older settings files.

## Uninstalling

- Delete the folder `sdmc:/3ds/sonnis/` (app, settings, history and log).
- If you installed the CIA, also remove it in System Settings → Data
  Management → Software.

## Controls

| Button | Now Playing | Lists (Browse/Settings) | Rooms |
|---|---|---|---|
| A | Play / Pause | Open / play | Control this room |
| B | — | Back | Back |
| X | Next track | Play whole album/playlist · *Queue:* remove track | Join this room to my group |
| Y | Previous track | Previous track · *Queue:* clear queue | Leave group |
| D-pad | ↑ Rooms · ↓ Browse · ← Shuffle · → Repeat | Move (←/→ page; change value in Settings) | Move |
| L / R | Volume down / up (hold to repeat) | same | same |
| START | Settings | Save & close settings | Settings |
| SELECT | — | Return to Now Playing | Return to Now Playing |

Touch works everywhere too: tap the big buttons, drag the volume slider,
drag lists to scroll, and tap the ▶ on an album row to play it without
opening it.

## Features

| Area | What works |
|---|---|
| Discovery | SSDP auto-discovery, zone-group topology, manual IP fallback, subnet scan, auto-rediscovery |
| Playback | Play/pause, next/prev, volume (room or group), mute, shuffle, repeat, progress |
| Now Playing | Title, artist, album, album art (JPEG/PNG), radio stream titles, elapsed/duration |
| Browse | Sonos Favorites, Sonos Playlists, Queue (play/remove/clear), Artists, Albums, Tracks, Genres, Radio, Recently Played |
| Rooms | Room list with availability, select room, join/leave groups (leaders hand off cleanly), pin favourite rooms |
| Personalize | 8 theme presets (incl. an animated tie-dye theme), 8 accent colours, per-colour hex overrides, clock format, volume step, square or spinning-vinyl album art |
| Song effects | Animated scenes on both screens that follow the artist (see [easter eggs](#personality-and-easter-eggs)) |
| Tools | Network diagnostics, a network log you can also read from a PC browser, and **Check for updates** |
| Persistence | Last room, pinned rooms, manual IPs, look & behaviour, play history |

### What needs the cloud (and why it's marked in the app)

Sonos only exposes **streaming-service browsing** (Spotify, Apple Music,
Amazon, …) and **account-wide "recently played"** through its cloud API. That
API needs OAuth and modern TLS, which isn't practical on this hardware.
Sonnis handles this like so:

- **Music Services** shows an explanation rather than a fake list.
- **Workaround:** add any album, playlist or station to *Sonos Favorites* in
  the official app. Favorites store their playback URI on the speaker, so
  Sonnis can play them locally, streaming-service content included.
- **Recently Played** is kept locally: it lists what you started from this
  console.

### Personalizing

From **Settings** (START):

- **Theme:** Midnight (default), Mono, Ocean, Forest, Plum, Daylight (light
  mode), Handheld (retro green), Deadhead (an animated tie-dye spiral that
  swirls faster while music plays, with rainbow bars; original artwork, no
  band logos).
- **Accent colour:** theme default, Amber, Coral, Sky, Mint, Violet, Gold,
  White. Text on accent-coloured buttons switches between black and white
  automatically, so it stays readable.

Changes preview live. For full control, edit `settings.ini` on a PC and
override any colour slot with a hex value:

```ini
[look]
theme = Ocean
accent = Coral
color.bg = #101418
color.accent = #FF8800
# slots: bg surface raised line text muted accent ok err
```

Settings are saved to `sdmc:/3ds/sonnis/settings.ini` (plain text, safe to
edit on a PC) and history to `sdmc:/3ds/sonnis/history.txt`.

## Known limitations

- **No streaming-service browsing** (see above); use Sonos Favorites.
- **No HTTPS.** Album art hosted on `https://` URLs shows a placeholder.
- **2.4 GHz Wi-Fi only, WPA2 at most** (a console limit): WPA3-only networks
  don't work.
- **Same subnet only.** The console and the speakers must be on the same
  local network; guest networks and client isolation block it.
- **Subnet scan covers one /24** (the 256 addresses around the console's).
- **Sleep:** when the console wakes up, Sonnis reconnects and refreshes the
  room list, which can take a few seconds.
- **Network log sharing** is visible to every device on your Wi-Fi while
  that screen is open (see [Diagnosing problems](#diagnosing-problems)).

## Safety and privacy

Sonnis is small and keeps to itself. Here is what it does, in plain words.

- **Who it talks to.** Only Sonos speakers on your own network (TCP port 1400
  and SSDP discovery on UDP port 1900), plus album-art links that a speaker's
  track information names. Those links are plain `http` and only work as
  numeric IP addresses; Sonnis never looks up web names for them. There is
  no account, no cloud service and no telemetry or analytics.
- **Check for updates.** The one exception: when you pick **Settings →
  Check for updates**, Sonnis asks GitHub (over HTTPS) which version is the
  latest. Only the version number is read; nothing is downloaded. It never
  checks on its own.
- **The network log page.** While the *Network log* screen is open, any
  device on your Wi-Fi can read the log at `http://<console-ip>:8080/`. It
  shows room names and speaker addresses. It is read-only and stops as soon
  as you leave that screen.
- **Files on the SD card.** Sonnis writes only inside `sdmc:/3ds/sonnis/`:
  `settings.ini` (speaker IDs, which include the speaker's hardware (MAC)
  address, and saved IP addresses), `history.txt` (what you played) and
  `debug.log` (network events). An SD card has no access protection, so
  anyone holding the card can read them. Don't post these files publicly.
- **Sonos has no password on its local control.** By Sonos's design, any
  device on the same network can already control the speakers, with or
  without Sonnis; Sonnis doesn't change that. If you share your Wi-Fi with
  devices you don't trust, put them on a guest network.
- **Homebrew.** Running it needs custom firmware, which is your own choice
  and risk. Sonnis doesn't modify system files, and you can delete it at any
  time. It is provided as is, without warranty (MIT licence).
- **Download from the right place.** Get Sonnis only from the official
  [GitHub releases page](https://github.com/Basis4ajake/sonnis/releases) and
  check your download against `SHA256SUMS.txt`. Never install a file named
  `sonnis-dev`: development builds are not for normal use.

Found a security problem? Please report it privately; see
[SECURITY.md](SECURITY.md).

## Network setup & troubleshooting

### Requirements

- The console and the Sonos speakers must be on the **same subnet** (for
  example, if the console is 192.0.2.25, the speakers should also start with
  192.0.2.).
- TCP port **1400** to the speakers and UDP **1900** multicast (SSDP) must be
  allowed.
- The speakers can be on 5 GHz, but the two bands must be bridged on the same
  LAN, which is normal for home routers.

### "No speakers found"

1. **Check the subnet.** In Settings, the *About* row shows the console's IP.
   In the Sonos app, *Settings → System → About My System* lists each
   speaker's IP. The first three numbers should match.
2. **Guest networks / client isolation** block device-to-device traffic.
   Connect the console to your main network.
3. **Multicast filtering** (common on mesh systems, "IGMP snooping" or
   "multicast enhancement" settings) can block SSDP discovery. Sonnis handles
   this itself. When SSDP finds nothing, it scans your subnet for port 1400
   (the top screen shows *"Scanning network…"*, about 5–7 s). It saves the
   first speaker it finds, so later launches connect straight away. If even
   that fails, use **Settings → Add speaker IP…** and enter any one speaker's
   IP. One speaker is enough, because it reports every room in the house.

   Discovery order: last known speaker → SSDP → saved IPs → subnet scan.
4. Give your speakers **DHCP reservations** on your router so their IPs
   don't change.

### Diagnosing problems

- **START → Network diagnostics** tests the connection to one speaker step by
  step.
- **START → Network log** lists recent failures and retries ("retry → OK"
  means a hiccup Sonnis recovered from). While that screen is open,
  `http://<console-ip>:8080/` serves the log to a PC browser on the same
  Wi-Fi. Any device on the network can read it during that time, and it
  contains room names and speaker addresses; it stops as soon as you leave
  the screen.

### "Living Room unreachable"

- The speaker may be powered off, rebooting, or have a new IP. Sonnis retries
  and runs discovery again after three failed polls. You can also force a
  refresh from **Rooms → Refresh**.
- After the console wakes from sleep, Sonnis checks the network and
  rediscovers speakers automatically.

### "Shuffle/repeat not available for this source"

Radio stations and line-in/TV sources have no queue, so Sonos rejects
play-mode changes for them.

### No album art

- Art from the speaker's own `/getaa` proxy (local library, most services)
  works.
- Art hosted on **https** URLs can't be fetched (no TLS), and very large
  images (over 2048 x 2048 pixels in total, over 4096 on a side, or over
  2 MB) are skipped. You'll see
  the placeholder note icon.
- To save bandwidth, turn art off in Settings.

### Can't play a Spotify / Apple Music item

Only items saved as **Sonos Favorites** or in the queue can be played
locally. Add them to Favorites in the Sonos app first.

## Reporting a problem

Open an [issue](https://github.com/Basis4ajake/sonnis/issues/new/choose) and pick *Bug report*, *Feature
request* or *Hardware report*.

The most useful thing to attach is the network log, `sdmc:/3ds/sonnis/debug.log`
(or open START → Network log and save `http://<console-ip>:8080/` from a PC).
**Read it first and remove anything private:** it contains your room names
and local IP addresses. Please don't post `settings.ini` or `history.txt`
publicly; they contain speaker IDs and what you played.

Security problems: please report them privately, see [SECURITY.md](SECURITY.md).

## Personality and easter eggs

Sonnis has a few hidden extras. All of them are optional, and none of them
change the default wording.

- **Song effects:** the background follows the artist on both screens: a
  tie-dye scene with dancing bears for the Grateful Dead family, a space
  disco laser show for The Disco Biscuits, and a Halloween storm with bats
  and lightning for Ozzy Osbourne and Black Sabbath. Party mode (below) can
  turn them off.
- **Party mode:** in Settings, press the **"Sonnis" version row** seven times
  to reveal a hidden row that forces any effect on every song, or turns song
  effects off.
- **Vinyl:** Settings → Album artwork → Vinyl makes the album art spin as a
  33⅓ record. Hold the circle pad to scratch through the song.
- Press **R at volume 100**: it goes to eleven.
- Press **↑↑↓↓←→←→ B A** for the bears. Do it in Settings on the About row,
  where the arrows do nothing else.

**Vocabulary: "Prince of Darkness" mode.** *Content warning: this optional
mode uses strong language.* Settings → Vocabulary switches the app's wording
to an explicit, heavy-metal style, room names included. It is **off by
default** (the setting reads "Polite"), nothing explicit is shown unless you
turn it on, and switching back to "Polite" restores the normal wording
immediately.
It is the same app and the same download either way.

## For developers

- **[CONTRIBUTING.md](CONTRIBUTING.md):** how to build, test and send changes.
- **[ARCHITECTURE.md](ARCHITECTURE.md):** threads, networking quirks of the
  2DS socket layer, drawing, the log server.
- **[docs/TESTING.md](docs/TESTING.md):** `make test` runs the host test
  suite on a PC (no devkitARM needed).
- **[docs/RELEASE.md](docs/RELEASE.md):** the release procedure and security
  checklist.
- **[docs/HARDWARE_TESTING.md](docs/HARDWARE_TESTING.md):** the hardware
  matrix and tester checklist.

Quick build, with devkitPro (devkitARM, libctru, citro2d/citro3d) installed
or in Docker:

```sh
make test     # host tests, no devkitARM needed
make          # sonnis.3dsx
docker run --rm -u $(id -u):$(id -g) -v "$PWD":/src -w /src devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5 make
```

**Dev builds** (`make DEV=1`, output `sonnis-dev.3dsx`) add Wi-Fi app upload
and crash-dump download to the Network log screen, for your own console
only. They stay off until you press **Y** on that screen, which shows a
one-time token to send with each request. Dev builds are never published.
See [CONTRIBUTING.md](CONTRIBUTING.md#dev-builds).

## License

MIT, see [LICENSE](LICENSE). Third-party code, tools and assets are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). "Sonos" is a trademark of
Sonos, Inc.; "Nintendo 2DS" and "Nintendo 3DS" are trademarks of Nintendo.

The logo, icon and banner are original artwork, drawn by `tools/make_art.py`.
Their lettering uses the [Fredoka](https://github.com/hafontia/Fredoka-One)
typeface (SIL Open Font License 1.1); the font itself isn't included.
