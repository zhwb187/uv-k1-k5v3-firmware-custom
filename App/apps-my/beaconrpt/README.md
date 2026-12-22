# Beacon RPT overlay app

`Beacon RPT` is [Beacon](../beacon/README.md) adjusted for sending Morse
through a **repeater that needs a TX sub-audio** (CTCSS / DCS). Beacon was made
for fox hunting on a simplex frequency. When testing it through a repeater, keep
the receiving radio well away from the transmitting one: next to it, the
receiver is blocked by the transmitter and hears nothing of the repeater's
output until the transmission ends.

Same operation as Beacon, except that it does **not transmit at launch**: the screen
shows `OFF / MENU TX` (with the settings) until you press `MENU`, which starts the
beacon at once; `MENU` again, during a transmission or the idle gap, stops it.
Started, it keys up on the TX VFO, repeats a CW identification for the TX window,
stays silent for the idle gap, and repeats. Changes:

- `tx_set_params` sets the TX channel's CTCSS/DCS with the carrier. The TX mute is
  lifted once and not toggled again: each mark enables the Tone1 generator
  (REG_70) and each space disables it. (A precaution, so that nothing can
  interrupt the sub-audio; Beacon, which mutes and unmutes for every element,
  also worked through a repeater.)
- No `CARR` mode: the PA is never gated (a repeater drops with the carrier). Key 4
  now sets the **speed** (5-30 WPM, default 12 = Beacon's 100 ms unit).
- No 50 ms tone burst at key-up: the tone path is set up with the tone off.
- A silent carrier (sub-audio only) before the first element so the repeater is
  open: the **lead time**, key `7`, 0-1500 ms in 50 ms steps, 500 by default (shown
  as `LEAD 500` at the top left while idle); and 300 ms after the last element
  before the PA goes off.
- The TX screen shows `SUB` when the channel's sub-audio is on and `NO SUB` when it
  has none (the repeater will not open: set a TX CTCSS/DCS on the channel).
- The default identification is the callsign alone (from the boot message); the fox
  identifiers (MOE, MOI, MOS, MOH, MO5, MO) are still selectable.

Keys: `1` TX window (5-60 s, 5 s a step) · `2` idle gap (5-600 s, 5 s a step) ·
`3` identification · `4` speed · `5` idle gap, 1 s a step · `6` TX window, 1 s a step ·
`7` lead time · `F` then a key reverses · **`MENU` starts / stops the beacon** · long `F` keypad lock · `EXIT` quit.
The window, gap, identification, speed and lead time are saved. It has no launcher shortcut.

Not tested on the air. Build: `cd App/apps/beaconrpt && bash build.sh` ->
`BeaconRPT.app`.
