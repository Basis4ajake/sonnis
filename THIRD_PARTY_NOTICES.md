# Third-party notices

Sonnis itself is released under the MIT License (see `LICENSE`). This file
lists everything in the repository or in the release files that comes from
somewhere else, and the points the project owner still has to confirm.
Where the rights are unclear, this file says so rather than assuming them.

## Code compiled into the app

### stb_image (vendored)

`source/third_party/stb_image.h`, version 2.34, by Sean Barrett and
contributors (http://nothings.org/stb). Only the JPEG and PNG decoders are
compiled in (`source/albumart.c`). It is offered under two licences; Sonnis
uses it under the MIT alternative:

```
MIT License
Copyright (c) 2017 Sean Barrett
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

(The alternative is a public-domain dedication; the full text of both is at
the end of the header file.) The upstream commit the copy was taken from is
not recorded; the version line in the header is the only provenance.

### devkitPro libraries (statically linked)

The app is linked against libraries from the devkitPro toolchain
(`devkitpro/devkitarm` container, pinned by digest in the workflows):

| Library | Use | Licence |
|---|---|---|
| libctru | 3DS system services | zlib licence |
| citro3d, citro2d | GPU drawing | zlib licence |
| libcurl 8.x | HTTPS for the update check | curl licence (below) |
| mbedTLS 2.28.x | TLS for the update check | Apache 2.0 (end of this file) or GPL 2.0; used under Apache 2.0 |
| zlib | Needed by the two above | zlib licence |
| newlib (C library), libgcc, libm | C runtime | various permissive licences; libgcc under the GCC Runtime Library Exception |

The zlib licence asks only that the origin is not misrepresented and that
the notice stays in source copies; it does not require a notice in binary
releases. Some newlib components carry BSD-style licences whose
binary-redistribution clause asks for their notice to be reproduced. Sonnis
releases are built with newlib 4.6.0 from devkitARM; its licence notices are
collected in `COPYING.NEWLIB` in the newlib sources
(sourceware.org/newlib). **Still to do:** ship that file's text with
releases, as `LICENSES/newlib.txt` in the ZIP.

libcurl's notice:

```
COPYRIGHT AND PERMISSION NOTICE

Copyright (c) 1996 - 2023, Daniel Stenberg, <daniel@haxx.se>, and many
contributors, see the THANKS file.

All rights reserved.

Permission to use, copy, modify, and distribute this software for any purpose
with or without fee is hereby granted, provided that the above copyright
notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF THIRD PARTY RIGHTS. IN
NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE
OR OTHER DEALINGS IN THE SOFTWARE.

Except as contained in this notice, the name of a copyright holder shall not
be used in advertising or otherwise to promote the sale, use or other dealings
in this Software without prior written authorization of the copyright holder.
```

`source/update_roots.h` holds eight public root certificates, copied unchanged
from Mozilla's list as packaged by `certifi` (MPL 2.0).

## Build tools (used, not shipped)

| Tool | Source | Licence | Notes |
|---|---|---|---|
| devkitARM, 3dsxtool, smdhtool | devkitPro | GPL and others | Produce the binaries; not part of them. |
| makerom | `3DSGuy/Project_CTR`, pinned commit | MIT | Built from source by `tools/get_ctr_tools.sh`. |
| bannertool | `carstene1ns/3ds-bannertool`, pinned commit | MIT, with bundled libraries under their own licences | Same. Its output (the banner) contains only Sonnis's own image and sound. |
| Pillow, Playwright (Chromium), qrcode | PyPI | MIT-CMU (HPND), Apache 2.0, BSD | Used by `tools/make_art.py` and `tools/make_qr.py` to draw the committed PNGs; not part of any build. |

## Files in the repository and the release

| File | What it is | Status |
|---|---|---|
| `icon.png` | App icon (Home Menu, Homebrew Launcher) | Original artwork (a red "S" wearing headphones) drawn by `tools/make_art.py`. No third-party characters, logos or images. Part of this project, MIT licence. |
| `meta/banner.png` | CIA banner image | Original artwork drawn by `tools/make_art.py`, lettered in Fredoka (see [Fonts](#fonts)). |
| `meta/logo.png` | README header | The banner drawn at 3x by `tools/make_art.py`. In the repository only; not shipped. |
| `meta/install-qr.png` | README QR code for FBI | Generated by `tools/make_qr.py`; encodes the latest-release `sonnis.cia` URL. In the repository only; not shipped. |
| `meta/banner.wav` | CIA banner sound | Synthesised by `tools/make_banner.py` (two sine tones). Not a recording. It does ship in the CIA. |
| `meta/sonnis.rsf` | CIA build settings | Written for this project from the documentation and RSF parser of makerom (3DSGuy/Project_CTR, MIT licence); it contains no text from any other project's RSF file. Its permission lists are factual system settings kept unchanged from earlier releases, so installed copies upgrade in place. A build input only; not shipped in the `.3dsx` or the ZIP. |
| Effects and animations | Drawn in code (`source/ui.c`) | Original code; no images from bands, labels or other apps. |

## Fonts

- **System font:** loaded from the console at run time. Not shipped.
- **Fredoka** (SIL Open Font Licence 1.1): used by `tools/make_art.py` to
  letter the logo and banner. Only the rendered PNGs are committed; the font
  file is **not** in the repository or any release. The OFL permits
  embedding rendered glyphs in images.
- **Inter** (optional): `tools/make_fonts.sh` can convert Inter (SIL Open
  Font Licence 1.1) into the app's RomFS. It is **not** in the repository,
  **not** built by default and **not** in any release. If it is ever
  shipped, the OFL text must ship with it (the script copies it).

## Sound

- **No recordings are in the repository, in its history, or in any
  release.** The only audio shipped is the synthesised banner sound
  (`meta/banner.wav`, in the CIA). The optional sound-bite feature (builds
  made with `SOUND=1`, never published) plays WAV files that the user puts on their own SD card.
- Recordings of any real person's voice are copyrighted (and the voice may
  carry personality rights). They must never be added to this repository or
  to a release. Documentation must not tell users where to get them.

## Names and trademarks

- "Sonos" is a trademark of Sonos, Inc. "Nintendo", "Nintendo 3DS" and
  "Nintendo 2DS" are trademarks of Nintendo. Sonnis is an independent hobby
  project, not affiliated with or endorsed by either company.
- Song effects are chosen by matching artist names in track metadata, and
  some effects and the optional vocabulary mode are named after or inspired
  by real performers. Using a real performer's name or nickname as a feature
  name is a publicity-rights question. The owner has chosen to keep these
  names as an affectionate tribute; this file does not claim any
  endorsement by, or affiliation with, the performers or their
  representatives. (The `ozzy` settings key must stay for settings
  compatibility, whatever the visible label.)

## Apache License 2.0 (mbedTLS)

```
Apache License
                           Version 2.0, January 2004
                        http://www.apache.org/licenses/

   TERMS AND CONDITIONS FOR USE, REPRODUCTION, AND DISTRIBUTION

   1. Definitions.

      "License" shall mean the terms and conditions for use, reproduction,
      and distribution as defined by Sections 1 through 9 of this document.

      "Licensor" shall mean the copyright owner or entity authorized by
      the copyright owner that is granting the License.

      "Legal Entity" shall mean the union of the acting entity and all
      other entities that control, are controlled by, or are under common
      control with that entity. For the purposes of this definition,
      "control" means (i) the power, direct or indirect, to cause the
      direction or management of such entity, whether by contract or
      otherwise, or (ii) ownership of fifty percent (50%) or more of the
      outstanding shares, or (iii) beneficial ownership of such entity.

      "You" (or "Your") shall mean an individual or Legal Entity
      exercising permissions granted by this License.

      "Source" form shall mean the preferred form for making modifications,
      including but not limited to software source code, documentation
      source, and configuration files.

      "Object" form shall mean any form resulting from mechanical
      transformation or translation of a Source form, including but
      not limited to compiled object code, generated documentation,
      and conversions to other media types.

      "Work" shall mean the work of authorship, whether in Source or
      Object form, made available under the License, as indicated by a
      copyright notice that is included in or attached to the work
      (an example is provided in the Appendix below).

      "Derivative Works" shall mean any work, whether in Source or Object
      form, that is based on (or derived from) the Work and for which the
      editorial revisions, annotations, elaborations, or other modifications
      represent, as a whole, an original work of authorship. For the purposes
      of this License, Derivative Works shall not include works that remain
      separable from, or merely link (or bind by name) to the interfaces of,
      the Work and Derivative Works thereof.

      "Contribution" shall mean any work of authorship, including
      the original version of the Work and any modifications or additions
      to that Work or Derivative Works thereof, that is intentionally
      submitted to Licensor for inclusion in the Work by the copyright owner
      or by an individual or Legal Entity authorized to submit on behalf of
      the copyright owner. For the purposes of this definition, "submitted"
      means any form of electronic, verbal, or written communication sent
      to the Licensor or its representatives, including but not limited to
      communication on electronic mailing lists, source code control systems,
      and issue tracking systems that are managed by, or on behalf of, the
      Licensor for the purpose of discussing and improving the Work, but
      excluding communication that is conspicuously marked or otherwise
      designated in writing by the copyright owner as "Not a Contribution."

      "Contributor" shall mean Licensor and any individual or Legal Entity
      on behalf of whom a Contribution has been received by Licensor and
      subsequently incorporated within the Work.

   2. Grant of Copyright License. Subject to the terms and conditions of
      this License, each Contributor hereby grants to You a perpetual,
      worldwide, non-exclusive, no-charge, royalty-free, irrevocable
      copyright license to reproduce, prepare Derivative Works of,
      publicly display, publicly perform, sublicense, and distribute the
      Work and such Derivative Works in Source or Object form.

   3. Grant of Patent License. Subject to the terms and conditions of
      this License, each Contributor hereby grants to You a perpetual,
      worldwide, non-exclusive, no-charge, royalty-free, irrevocable
      (except as stated in this section) patent license to make, have made,
      use, offer to sell, sell, import, and otherwise transfer the Work,
      where such license applies only to those patent claims licensable
      by such Contributor that are necessarily infringed by their
      Contribution(s) alone or by combination of their Contribution(s)
      with the Work to which such Contribution(s) was submitted. If You
      institute patent litigation against any entity (including a
      cross-claim or counterclaim in a lawsuit) alleging that the Work
      or a Contribution incorporated within the Work constitutes direct
      or contributory patent infringement, then any patent licenses
      granted to You under this License for that Work shall terminate
      as of the date such litigation is filed.

   4. Redistribution. You may reproduce and distribute copies of the
      Work or Derivative Works thereof in any medium, with or without
      modifications, and in Source or Object form, provided that You
      meet the following conditions:

      (a) You must give any other recipients of the Work or
          Derivative Works a copy of this License; and

      (b) You must cause any modified files to carry prominent notices
          stating that You changed the files; and

      (c) You must retain, in the Source form of any Derivative Works
          that You distribute, all copyright, patent, trademark, and
          attribution notices from the Source form of the Work,
          excluding those notices that do not pertain to any part of
          the Derivative Works; and

      (d) If the Work includes a "NOTICE" text file as part of its
          distribution, then any Derivative Works that You distribute must
          include a readable copy of the attribution notices contained
          within such NOTICE file, excluding those notices that do not
          pertain to any part of the Derivative Works, in at least one
          of the following places: within a NOTICE text file distributed
          as part of the Derivative Works; within the Source form or
          documentation, if provided along with the Derivative Works; or,
          within a display generated by the Derivative Works, if and
          wherever such third-party notices normally appear. The contents
          of the NOTICE file are for informational purposes only and
          do not modify the License. You may add Your own attribution
          notices within Derivative Works that You distribute, alongside
          or as an addendum to the NOTICE text from the Work, provided
          that such additional attribution notices cannot be construed
          as modifying the License.

      You may add Your own copyright statement to Your modifications and
      may provide additional or different license terms and conditions
      for use, reproduction, or distribution of Your modifications, or
      for any such Derivative Works as a whole, provided Your use,
      reproduction, and distribution of the Work otherwise complies with
      the conditions stated in this License.

   5. Submission of Contributions. Unless You explicitly state otherwise,
      any Contribution intentionally submitted for inclusion in the Work
      by You to the Licensor shall be under the terms and conditions of
      this License, without any additional terms or conditions.
      Notwithstanding the above, nothing herein shall supersede or modify
      the terms of any separate license agreement you may have executed
      with Licensor regarding such Contributions.

   6. Trademarks. This License does not grant permission to use the trade
      names, trademarks, service marks, or product names of the Licensor,
      except as required for reasonable and customary use in describing the
      origin of the Work and reproducing the content of the NOTICE file.

   7. Disclaimer of Warranty. Unless required by applicable law or
      agreed to in writing, Licensor provides the Work (and each
      Contributor provides its Contributions) on an "AS IS" BASIS,
      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
      implied, including, without limitation, any warranties or conditions
      of TITLE, NON-INFRINGEMENT, MERCHANTABILITY, or FITNESS FOR A
      PARTICULAR PURPOSE. You are solely responsible for determining the
      appropriateness of using or redistributing the Work and assume any
      risks associated with Your exercise of permissions under this License.

   8. Limitation of Liability. In no event and under no legal theory,
      whether in tort (including negligence), contract, or otherwise,
      unless required by applicable law (such as deliberate and grossly
      negligent acts) or agreed to in writing, shall any Contributor be
      liable to You for damages, including any direct, indirect, special,
      incidental, or consequential damages of any character arising as a
      result of this License or out of the use or inability to use the
      Work (including but not limited to damages for loss of goodwill,
      work stoppage, computer failure or malfunction, or any and all
      other commercial damages or losses), even if such Contributor
      has been advised of the possibility of such damages.

   9. Accepting Warranty or Additional Liability. While redistributing
      the Work or Derivative Works thereof, You may choose to offer,
      and charge a fee for, acceptance of support, warranty, indemnity,
      or other liability obligations and/or rights consistent with this
      License. However, in accepting such obligations, You may act only
      on Your own behalf and on Your sole responsibility, not on behalf
      of any other Contributor, and only if You agree to indemnify,
      defend, and hold each Contributor harmless for any liability
      incurred by, or claims asserted against, such Contributor by reason
      of your accepting any such warranty or additional liability.

   END OF TERMS AND CONDITIONS
```
