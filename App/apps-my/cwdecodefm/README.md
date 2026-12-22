# CW Decode FM overlay app

`CW Decode FM` decodes Morse sent as a keyed audio tone on an FM carrier
(MCW / F2A), the counterpart of [CW Decode](../cwdecode/README.md), which reads a
keyed carrier (A1A) from the RSSI. Here the carrier stays up and only the tone
is keyed, so the RSSI says nothing: the app samples the demodulated FM audio on
PA4 (the resident capture service, 9.6 kHz, as APRS RX does) and a Goertzel
filter measures the level of the chosen tone over 10 ms blocks. That level, in
dB, replaces the RSSI in CW Decode's adaptive threshold, mark / space timing
and character decoder, which are unchanged.

Pair it with [CW Keyer FM](../cwkeyerfm/README.md) (same default tone, 1000 Hz).
The squelch must open on the carrier: with it closed the audio is silent. The
speaker follows the squelch.

Controls: `UP`/`DOWN` scroll · `0` speaker · `*` font · `1` threshold margin
(`F` then `1` lowers; default 10 dB, 6-40: the level of a tone bin in noise
fluctuates by about 5.6 dB) · `2` WPM bias · `3` tone +50 Hz (300-1500 Hz,
default 1000; `F` then `3` lowers; recalibrates) · `4` recalibrate (keep the tone
off while `KEEP TONE OFF` shows) · `5` clear · `MENU` help · `EXIT`.
Capsules: `THR` and `WPM`, `LVL` (the tone level in dB) and `TONE` (Hz), `MORSE`.
The tone, margin, font and speaker are saved.

Not tested on the air. Build: `cd App/apps/cwdecodefm && bash build.sh`.
