# APRS TX ACK: APRS beacon that listens for the answer

[APRS TX](../aprstx/README.md) plus a 3 s listening window after every frame
(PTT / MENU or the beacon timer). The radio stays in receive and the speaker
follows the carrier squelch, as the Tone Call app does: when a station answers,
even with a short burst, you hear it (the hiss, the data tones). There is no
decoding.

| Event in the window | Result |
|---|---|
| The squelch opens (40 ms, after a 200 ms guard that skips our own TX tail) | the carrier is heard, then a rising double beep, `ACK -87dBm`, ack counter +1 |
| Nothing opens the squelch | one low beep, `No ACK` |

For the window the squelch is set to level 1, the most sensitive that is not off,
whatever the radio's setting (the level-1 thresholds from the radio's calibration
data, written to the BK4819 registers; the radio's own level comes back at the
next send or at exit), and the speaker stays on 0.3 s after the carrier ends.
This needs the Labs system services (`sysinfo` capability): without them the
radio's own squelch level is used.

The status bar shows a `LISTEN` capsule (x = 40, after the title) while
listening. EXIT cuts the window short. Bottom row (y = 49, the last one the
7-line frame buffer shows): the state on the left, `ack2/3` on the right (frames
answered / frames sent). The detection is the carrier only: on a busy channel
any traffic opens the squelch, and The window is `ACK_WIN_MS` in `aprstxack_app.c`.

Display: as APRS TX, the source in bold on line 0, the body in the small font
(18 characters a row); UP / DOWN (held; LEFT / RIGHT on the UV-K1) scroll all of
it, with ▲ / ▼ marks in the status bar.

Beacon content: read from the profile of the **APRS TX** app (callsign, SSID,
position, path, symbol, comment), through a configuration proxy: the descriptor
at this app's asset offset 0 makes `cfg_load` return APRS TX's profile block
(read only, never written back). Install APRS TX (1.4 or later) and APRS Edit
next to this app: key 0 here opens APRS Edit, whose top-level EXIT saves the
profile and returns to this app. Without APRS TX the screen shows
`No profile/callsign`. 

`cfg_save` in proxy mode would write the profile, so the tone level, twist and
beacon interval are not saved either: level 66, twist 0 and the beacon off at
each launch. There is no compact view.

Keys: PTT / MENU send · UP / DOWN scroll · 1, F+1 tone level up / down (REG_70
gain 10-127, step 4, default 66) · 2, F+2 twist up / down (2200 Hz gain = level
x (8 + tw) / 8, tw -4..+8) · 3 beacon interval, F+3 beacon off · 0 open APRS Edit
· F+0 clear the counters · EXIT quit. Bottom row: `lvl 66  tw +0` on the left.

Build (WSL, user `wen`: toolchain in `~/tools`, Python in `~/miniconda3`):
`cd App/apps/aprstxack && bash build.sh` -> `APRSTXACK.app` (3448 B).
