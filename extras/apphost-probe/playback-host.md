# Playback-backed games on GR IV 1.21 GRMod

**Status: lens retraction and Game Boy sound confirmed on camera.** **Run** requests native gallery mode; **hold MENU for half a second** to close the game and return to shooting. A tap does not exit. **Hold DISP while selecting Run** to use the original shooting overlay. The [supported GRMod image](grmod-121-compat.md) requests live-view STOP on gallery entry and arms a separate delayed lens retract. This does not establish sensor power rail state or battery savings.

## Firmware evidence (A32)

| Seam | Observed contract |
| --- | --- |
| Mode request | The native AppEvent dispatcher accepts `0x89` for playback (`0x5325c5c0`, mode family `0x04000000`) and `0x8a` for shooting (`0x5325c618`, `0x08000000`). Dispatch with `0x5325eb24(dispatcher,event,0,0)` only after unwinding the launch or close callback. Use the native admission checks. A queued request is not a successful switch. Current controller ID and object: `0x5325eec0` and `0x5325ed04`. The physical PLAY path is AppEvent 29 with a native-owned payload; don't synthesize one on the stack. |
| Stop and restart | Controller entry `0x53185798` applies the live-view property through `0x53185164`. Shooting command `0x4241080d` takes payload 2 for STOP and 1 for START. Completion `0x532726fc` settles ShootingModel `+8` to 1 (stopped) or 2 (running), and clears `+0xa`. |
| Lens timer | The playback controller property flows through `0x53185464` to the shutdown model setter `0x53261380`, which arms the native 60,000 ms timer or follows a native immediate condition. Callback `0x5326110c` checks the timer ID; command wrapper `0x533ae30c` requests retract. The shooting controller owns return from playback. Do not call the standalone motor commands or `CIS_POWER_OFF` from either game. |
| Display | PlaybackSingle and PlaybackError use `Controller::Draw` (`0x5318480c`) → `Canvas::Draw` (`0x535919d4`). The existing guarded post-child hook at `0x53591aa0` is downstream. Draw call site `0x531848b0` has the controller in `r8`, canvas in `r0`, and slot in `r4`. Don't assume playback uses the ADJ canvas or hard-code slot 0 as the LCD. |
| Input and tick | Candidate controller event hook `0x53184ea0` (`b060d4e1`), after common input/shutdown observers, before native actions: owner `r7`, event `r4`; replay `ldrh r6,[r4]` if unhandled, handled exit `0x53184f38`. Native gallery timers show that the App task's timer service is available outside live view. Held buttons already come from the physical switch model. |

## Implementation and first hardware check

The host uses a bounded request/wait/active/return handoff in `runtime/app_playback.h`. ADJ teardown releases its canvas, not the pending game. Drawing binds to a registered, validated playback bitmap and the launch row’s own painter. Native power, PLAY, and shutter events pass through. A refused mode change falls back to the original ADJ if it still exists; an unsupported gallery canvas returns to shooting. Hold MENU stops owned audio, flushes Game Boy battery RAM, and requests native shooting after cleanup.

The host contract exercises both mode paths, draw ownership, input, timeout, and the MENU hold across clock wrap. The camera test confirmed lens retraction and clear Game Boy audio. DOOM starts unmuted, and gallery volume uses raw front/rear dial detents rather than ADJ-specific actions. The camera played effects, voices and music. The [revised FM soundtrack and gain](../doom-classic/README.md#audio) still need a hardware check. Empty/error gallery behavior and battery savings have not been verified.
