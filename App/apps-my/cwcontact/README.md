# CW Contact overlay app

An ordinary FM contact screen with a stored CW message added. Everything uses the
current channel: TX frequency and TX CTCSS/DCS for sending, RX frequency and RX
CTCSS/DCS for receiving.

- `PTT` transmits voice (mic live while held); released, the receiver comes back.
- `MENU` sends the CW message once (Tone1 keyed on the carrier, as
  [Beacon RPT](../beaconrpt/README.md): 500 ms silent lead, 300 ms tail);
  `MENU` / `EXIT` / `PTT` during the send stops it. The character being sent is underlined.
- `0` hands over to [CW Edit](../cwedit/README.md) to edit the message; saving there
  returns here.
- `UP`/`DOWN` (`LEFT`/`RIGHT` on K1) sets the speed, 5-40 WPM (saved). `EXIT` quits.
- Receiving: the speaker opens when the squelch is open and, if the channel has an
  RX CTCSS/DCS, once that tone is detected.

The message (up to 64 characters: A-Z, 0-9, `/`, space) is the app's mutable asset
block (`cwcontact_profile.h`), edited by CW Edit through the configuration proxy, as
APRS TX / APRS Edit; the local 16-byte config only holds the speed. **Both
`CWContact.app` and `CWEdit.app` must be installed.** Updating CW Contact resets the
message to its default (first run: `CQ CQ CQ DE <call> <call> K` from the boot message line 1, else `CQ CQ CQ DE TEST K`).

Not built or tested on the air. Build: `./compile-app.sh cwcontact cwedit`.
