# FW 13.60 notes

Status of dcord on PS5 firmware 13.60, from one jailbroken console (kernel
firmware `13600007`). Everything here is split into **verified** and
**not verified**. Nothing in the second list should be read as working.

## Credit

The approach of accepting FW 13.60 in the overlay's firmware gate comes from
[Booskazed/ps5-discord](https://github.com/Booskazed/ps5-discord) (branch
`lab/audio-out-probe`), which is AGPL-3.0. Thank you, Booskazed. This
change re-applies that idea onto `develop`. All existing licence headers are
unchanged (`overlay/src/core/parent.cpp` stays `GPL-3.0-or-later`; the other
touched files stay `AGPL-3.0-or-later`).

## What was verified on a real 13.60 console

Method (no screenshots or claims beyond this log):

1. Built the overlay worker and the six mode cores with ps5-payload-sdk v0.42
   in an `ubuntu:24.04` container (clean build, `-Werror`).
2. Sent `dcord-overlay-service.elf` to the console through elfldr (port 9021).
3. Read `/data/dcord/logs/overlay-loader.log` back with a small file-reader
   payload.

Result, from that log:

```
START build=... firmware=13600007 sdk=13600007 mode=service   (gate passed; the old build printed REFUSED: only FW13.00)
AUDIO sceAudioOutInit/Open/Output/Close   resolved (module 191)
AUDIO sceAudioInOpen/Input/Close          resolved (module 493)
RELAY pthread_create/join/socket/connect/send/recv/poll/setsockopt/__error resolved
LOADER target=58 mapped=1 thread=1 detached=1 auth_restored=1 unresolved=0
```

So, on 13.60 with the gate change: the relay worker loads into SceShellUI,
the `sceAudioOut*` / `sceAudioIn*` symbols resolve and the worker holds them,
there are no unresolved symbols, and SceShellUI did not crash.

## Live-test findings (owner testing Go Live on the same console)

1. **Works partly.** A Discord friend could briefly see the streamed PS5
   screen.
2. **Audio re-routed to the DualSense speaker** when Go Live started.
3. **Controller problems:** pressing the PS button (the choose-profile prompt)
   killed the pad and the stream, and a wireless controller dropped the
   session immediately.

These are observations, not fixes. This PR does not claim to resolve any of
them.

## What is NOT verified

- That in-call voice works end to end on 13.60 (talking and hearing while a
  game is in front). Only the relay loading and holding the audio symbols is
  verified.
- That any audio routing issue is fixed. (`golive_keep_pad=1` stopping the
  controller drop was later confirmed; see the capture section below.)
- That a Go Live picture stays non-black or stable for a full session, or for
  any particular title.
- The diagnostics commit (`golive: Remote Play diagnostics and
  golive_keep_pad pref`) was written against `develop`; the owner's console
  build carried equivalent changes, but this exact commit has not been built
  and run on a console in this form.
- Nothing about firmware other than 13.00 (upstream) and 13.60 (this report).
- `golive_keep_pad` only affects the Remote Play path; upstream marks that
  path as parked on `develop` (`golive_method` is forced to 0), so the pref
  has no effect on the default wireless capture path.

## What the diagnostics are for

They are meant to turn "the stream died" into something a log can explain:
chiaki's quit reason in the alert and log, a distinct message when the console
asks for a login PIN (pairing expired), and the USB interface/endpoint layout
plus the errno of each failing USB step in the DualSense bridge.

## Go Live capture on 13.60: `sceAvcap2OpenVideo` returned `0x81950008`

### Cause

On 13.60 the wireless Go Live path ended with "The console's encoder would
not open". `capture.log` showed `sceAvcap2Initialize`,
`sceAvcap2GetVideoOutMode`, the resource-arbitrator calls and
`sceAvcap2EnableScanInEncode` all returning 0, then
`sceAvcap2OpenVideo returned 0x81950008`. `broadcast.log` recorded
`frames=0 keyframes=0`.

The helper (`capture/src/helper.c`) always wrote the parameter block that
SceRemotePlay builds on FW 13.00. On 13.60 SceRemotePlay builds a different
block (0x2e8 bytes after the output slot, with the two buffer descriptors the
encoder service returns, different rate and buffer fields, and the two floats
at 0x238/0x23c left at 0.0). The encoder rejects the 13.00 block with
`0x81950008` regardless of the mode, id or size field.

### Fix

`helper.c` now detects 13.60 (`kern.sdk_version >> 16 == 0x1360`) and opens
the encoder with a short fallback chain. Each attempt is tried without and
then with `EnableScanInEncode`, and every result is logged as a `probe:` line
in `capture.log`:

1. the 13.60 block with the service's buffer descriptors;
2. the 13.60 block alone;
3. the 13.00 block (the previous behaviour, as a last resort).

On 13.60 the stream buffer is also pre-filled as SceRemotePlay does before
`sceAvcap2Start`, and the start is first tried without `SetVideoBitrate`,
then with it. FW 13.00 keeps the old path unchanged.

The 13.60 block, the open/start sequence and several robustness fixes (encoder
budget release, empty-read retry, heartbeat clamp) are ported from
[Booskazed/ps5-discord](https://github.com/Booskazed/ps5-discord), branch
`community`, `capture/src/helper.c` (see also upstream issue #13). That file
is `GPL-3.0-only`, the same licence as dcord's `capture/`, so the existing
licence header is kept unchanged. Credit: Booskazed.

### Status

- **Verified on a real 13.60 console (owner-tested):** with this helper
  installed, the encoder opens and Go Live streams a picture.
- **Verified on the same console:** with `golive_keep_pad=1` the controller
  no longer disconnects during Go Live.
- **Verified on the same console:** the in-game overlay (SceShellUI) loads
  and its panel works over a running game. The overlay panel code itself is
  not part of this PR.
- **Not verified:** FW 13.00 regression testing of the new helper, other
  13.60 consoles, HDR / 60 fps / 1080p modes, and long sessions.
