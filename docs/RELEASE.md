# Releasing Sonnis

A release is three files built by CI from a tag: `sonnis-<version>.zip`
(for the Homebrew Launcher), `sonnis.cia` (Home Menu) and `sonnis.3dsx`
(the bare app), plus `SHA256SUMS.txt`. CI creates a **draft** GitHub
Release; a person reviews it and publishes it.

## Versions

The version lives in one place: `VERSION` in the `Makefile`
(`make print-version`). Everything else follows from it:

| Where | How it gets the version |
|---|---|
| About row in Settings, diagnostics header | `APP_VERSION` compiler define |
| HTTP `User-Agent` sent to speakers | `APP_VERSION` |
| CIA title version | `-major/-minor/-micro` from `VERSION` |
| ZIP name | `dist/sonnis-$(VERSION).zip` |
| Git tag | must be `v$(VERSION)`; CI fails otherwise |
| Release notes | `release-notes/v$(VERSION).md`; CI fails if missing |
| Dev builds | `$(VERSION)-dev`, title "Sonnis (dev)"; `tools/verify_release.py` rejects both in release artifacts |

Use [semantic versioning](https://semver.org): patch for fixes, minor for
new features, major if `settings.ini` compatibility ever had to break
(which the project rules forbid, so in practice never).

## Steps

1. **Prepare on a branch.**
   - Set `VERSION` in the `Makefile`.
   - Write `release-notes/v<version>.md` for users: what changed, which file
     to download, supported hardware (only models in the *Tested* column of
     [HARDWARE_TESTING.md](HARDWARE_TESTING.md) may be called tested),
     known limitations, how to update.
   - Update `README.md`, `ARCHITECTURE.md`, `SECURITY.md` and `CLAUDE.md`
     if behaviour changed.
2. **Build and check locally** with the pinned image (see below). All of it
   must pass.
3. **Test on a console** (at least the original 2DS) with the release
   build, not a dev build: run the checklist in
   [HARDWARE_TESTING.md](HARDWARE_TESTING.md). Record the result.
4. **Merge** to `main` once CI is green.
5. **Tag** `v<version>` on that commit and push the tag. CI runs all tests,
   builds, checks every artifact, and creates a draft release with the
   files, checksums and your notes.
6. **Review the draft** (the security checklist below), then publish it.

### Local build and check

```sh
IMG=devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5
run() { docker run --rm -u $(id -u):$(id -g) -v "$PWD":/src -w /src "$IMG" "$@"; }

run make test                      # host tests, sanitizers, language check
run sh tools/get_ctr_tools.sh      # once: makerom + bannertool from pinned commits
run make clean
run make cia                       # release build + sonnis.cia
run make dist                      # dist/sonnis-<version>.zip
run make verify-release            # no dev-only or sound code in .3dsx, .cia, ZIP
run make print-version
```

The dev build must still compile, but in a separate step and never next to
release files you are about to publish:

```sh
run make DEV=1 SOUND=1 && run python3 -I tools/verify_release.py --expect-dev sonnis-dev.3dsx
```

## Release security checklist

Tick every item before publishing the draft.

**Build and artifacts**

- [ ] CI is green on the tagged commit: host tests (gcc and clang,
      ASan/UBSan, ThreadSanitizer, fuzz), release, CIA and dev builds.
- [ ] `tools/verify_release.py` passed on the `.3dsx`, the `.cia` and the
      ZIP in the build job **and** again in the release job, and the
      `--expect-dev` control passed on the dev build.
- [ ] The draft has exactly: `sonnis-<version>.zip`, `sonnis.3dsx`,
      `sonnis.cia`, `SHA256SUMS.txt`. No `-dev` file, no `.elf`, no `.map`.
- [ ] The ZIP contains only `3ds/sonnis/sonnis.3dsx`, `README.md`,
      `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- [ ] Version: tag, `make print-version`, release notes file name and the
      About row on the console all agree.
- [ ] Download the files from the draft and compare them with
      `SHA256SUMS.txt`.

**Code and configuration**

- [ ] `git diff <previous tag>..<new tag>` reviewed. Any change to
      `logserver.c`, the parsers or the socket code has tests.
- [ ] No new code inside `#ifdef SONNIS_DEV` or `SONNIS_SOUND` that is
      reachable without those defines; any new dev-only string that
      identifies the feature is added to the markers in
      `tools/verify_release.py`.
- [ ] Code scanning (CodeQL) shows no open alerts; fixed, not dismissed.
- [ ] Every action in `.github/workflows/` is pinned to a full commit SHA;
      workflow permissions are unchanged or narrower.
- [ ] The devkitARM image digest is unchanged, or the bump was tested on a
      console.
- [ ] `tools/get_ctr_tools.sh` still pins and verifies its commits.

**Content and privacy**

- [ ] `make test`'s language check passed: default wording clean, explicit
      vocabulary only in `source/ozzy.c` and off by default.
- [ ] No secrets, personal details, real IP or MAC addresses, speaker IDs,
      real logs, settings, crash dumps or screenshots of a real home in the
      diff, the release notes or the attachments.
- [ ] No audio recordings, and no artwork or fonts without a licence that
      allows it ([THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) is
      current).
- [ ] Release notes and README claim "tested" only for models in the
      *Tested* column of the hardware matrix.

**After publishing**

- [ ] The *latest release* link in the README downloads the new ZIP.
- [ ] Scanning the README's QR code with FBI installs the new `sonnis.cia`
- [ ] Old test pre-releases (`test-*` tags) that are no longer needed are
      deleted, so the Releases page stays readable
      (it uses `releases/latest/download/sonnis.cia`, so the asset name
      must stay exactly `sonnis.cia`).
- [ ] Watch new issues for a few days, especially hardware reports.

## Not automated (yet)

- **Build provenance attestations** (`actions/attest-build-provenance`)
  would let users verify that a file was built by this repository's CI.
  It needs `id-token: write` and `attestations: write` in the release job;
  worth adding once the release flow is otherwise settled.
- **Reproducible builds:** the same tag built twice is not checked to give
  identical bytes.
