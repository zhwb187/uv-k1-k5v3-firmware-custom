# APRS RX EDIT

Sets the home position that APRS RX DST measures distance and bearing from.

The position is the 12-byte `HOME` block at the end of APRS RX DST's assets
(marker `ARHM`, then latitude and longitude as signed 32-bit integers in 1/100
arc-minute, S and W negative; 0, 0 = not set). APRS RX EDIT declares that block
in its own asset prefix (the configuration proxy of `app_config_proxy.h`, as APRS
Edit does for APRS TX): the offset and marker are read from
`../aprsrxdst/gen_assets.py` at build time. The loader writes the block when the
app exits; if APRS RX DST is not installed the screen shows `NO TARGET`.
Requires firmware with the configuration proxy (Labs 6.2.0 or later).

| Key | Action |
|---|---|
| `0`-`9` | Set the digit under the cursor, move to the next |
| `UP` / `DOWN` (UV-K1: `LEFT` / `RIGHT`) | Move the cursor (held: repeats) |
| `*` | Flip N/S (cursor on latitude) or E/W (on longitude) |
| `PTT` | Open the list of 15 presets (see below) |
| `EXIT` | Clamp (latitude <= 90, longitude <= 180, minutes <= 59), save if changed, quit |

### Presets

`PTT` opens a list of 15 positions: two rows at the top in the 16 x 16 font (each starts
with its number 1-15, then the name, if any; `>` marks the selection), a blank 8-pixel line,
then the selected preset's latitude (`48 50.90N`) and longitude (`002 16.25E`) in the normal
8-pixel font, one line each. Each preset has a name (up to 10 bytes, GBK allowed) and a
latitude and longitude. No key hints. `UP`/`DOWN` pick (reversed: `UP` = next), `0`-`9` jump (`0` = 10), `MENU`/`PTT` copy the
preset into the editor, `EXIT` goes back. The presets are 15 x 20 bytes (marker
`ARPR`, then latitude, longitude, name[12]) at the end of this app's assets, edited
only from CHIRP (`f4hwn.chirp.v7.0.0-cn-aprs.py`: "APRS RX EDIT presets", and
"APRS RX DST position" for the current home).

### Return to APRS RX DST

When opened with key `0` from APRS RX DST, `EXIT` (after saving) hands back to it.

Setting 00 00.00 N / 000 00.00 E turns the distance row off.
Build: `aprsrxdst` and `aprsrxedit` are copied side by side, then `build.sh` in each.

## Picking a position for APRS Edit

APRS Edit hands over to this app with `PTT` on its `LAT` / `LON` item: the list of
presets opens at once, `MENU` / `PTT` hand the chosen position back (latitude, longitude
and the hemispheres, 15 bytes) and `EXIT` cancels. The home position of APRS RX DST is
not touched. The same 15 presets thus serve both apps.
