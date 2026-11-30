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
- That `golive_keep_pad` fixes the controller/profile-prompt drop, or that
  any audio routing issue is fixed.
- That a Go Live picture stays non-black or stable for a full session, or for
  any particular title.
- The diagnostics commit (`golive: Remote Play diagnostics and
  golive_keep_pad pref`) has been written against `develop` but has **not been
  compiled or run on a console in this form.**
- Nothing about firmware other than 13.00 (upstream) and 13.60 (this report).
- `golive_keep_pad` only affects the Remote Play path; upstream marks that
  path as parked on `develop` (`golive_method` is forced to 0), so the pref
  has no effect on the default wireless capture path.

## What the diagnostics are for

They are meant to turn "the stream died" into something a log can explain:
chiaki's quit reason in the alert and log, a distinct message when the console
asks for a login PIN (pairing expired), and the USB interface/endpoint layout
plus the errno of each failing USB step in the DualSense bridge.
