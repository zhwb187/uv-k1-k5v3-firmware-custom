# CW Keyer FM overlay app

`CW Keyer FM` is [CW Keyer](../cwkeyer/README.md) for tone-keyed FM (MCW / F2A):
the same straight / paddle keyer, debounce, settings, help page and S-meter, with
the RF side changed. The carrier stays up for the whole session and only an
audio tone is keyed, as Beacon does in its TONE mode:

1. `tx_set_params`: carrier and PA, and the TX channel's CTCSS/DCS, so a repeater
   opens. While on the air the status bar shows `TX SUB` when the sub-audio is on
   (REG_51), `TX` when the channel has none;
2. the Tone1 generator is set up at the chosen tone with the tone off (as
   `BK4819_TransmitTone`, without its 50 ms tone burst), the TX mute is lifted
   for good, and a silent carrier (sub-audio only) goes for the **lead time** (key 7: 0-1500 ms in 50 ms steps, 500 by default;
   Beacon RPT uses 600 ms on a repeater)
   before the first mark. The first key press of a session therefore starts
   after the lead time plus about 50 ms; press a short dummy dit first to open a repeater;
3. each mark enables Tone1 (REG_70), each space disables it. Unlike Beacon, which
   toggles the TX mute (REG_50) for every element (fine for fox hunting on a
   simplex frequency), the mute is never touched, so nothing can interrupt the
   CTCSS/DCS between elements and a repeater keeps its squelch open;
4. after the last mark the carrier hangs for the break-in delay, then `tx_end`
   returns to normal FM reception, the speaker following the squelch.

The local sidetone is the Tone1 generator on AF output 3, silent while it is off.

Controls: `PTT` straight key · `SIDE1`/`SIDE2` straight keys or a single paddle ·
`0` speaker · `1` STRAIGHT / PADDLE · `2` speed (5-60 WPM) · `3` tone (300-1500
Hz, 50 Hz steps, default 1000) · `4` break-in (250-1500 ms) · `5` paddle order ·
`6` tone level (10-127, step 4, default 66, as APRS TX) · `7` lead time (shown as `LEAD 500`, between the two columns of the bottom line) · `F` then the key lowers ·
`MENU` help · `EXIT`. Everything is saved on exit. No frequency tuning, crystal
correction or PA ramp: those belong to the A1A keyer.

Pair it with [CW Decode FM](../cwdecodefm/README.md) on the other radio.
Not tested on the air: the keying clicks of enabling / disabling Tone1 and the
sidetone route need checking on the radio.
Build: `cd App/apps/cwkeyerfm && bash build.sh`.
