# F V2 Rev.D range storage

Build from the repository root with `make -B -C NANOVNA_F_V2 LMR=1`. The
option is off by default. This is a Rev.D-only build option. The Rev.D image uses the Rev.C size policy with
the hardware, RF and pixel loops at -O2. The board check refuses other maps.

Run `bash tools/sim/fv2_lmr.sh` from a Linux checkout for the ASan/UBSan
test. It maps an anonymous bank at the firmware's flash addresses and
simulates erase, programming and power loss. It does not access a device.

The two 2 KiB sectors at 0x0808D000 and 0x0808D800 follow DipStick 2.0's
settings, results and six calibration slots. They hold alternating copies
of the named band list. Each copy has a version, address, generation, size,
CRC-32 and last-written commit word. Boot checks both, ignores incomplete
or damaged copies, and takes the newest intact generation. Unknown committed
versions lock the pair against writes. If neither copy is valid the list
starts empty. No boot-time conversion writes to a legacy slot. No changes to
the bootloader, application boundary, stock settings or update drive.

## Custom Bands

Open Antenna Check, BANDS, Custom Bands. PAGE switches between two pages
of eight slots. Choose a row, tap Name and type up to ten characters.
Enter start, stop and an optional target using kHz or MHz. The hardware
range is 50 kHz to 3 GHz with a minimum span of 10 kHz. A blank target
defaults to the midpoint. SAVE selects the exact sweep and opens the
calibration picker when no calibration covers it. Reopen a row to edit,
rename or delete it. Deletion needs a second tap.

Tune starts at the target. SWR, Smith, R + jX, Loss / Gain and Filter Check
use the selected sweep. Choke Check and Multi-band Scan retain their own
groups. The legacy Custom range is still separate. Named selections use
power-on code 30. Saved Results retain the 2.0 Custom code and frequency
pair so a later rename or deletion cannot relabel a saved result.

## LMR

BANDS > LMR has nine editable measurement ranges in MHz. Low band covers
30-50, VHF 150-174 and UHF 380-512, with 380-400, 406-420, 450-470 and
470-512 subsets. The 700 and 800 rows cover 758-805 and 806-869. These
are measurement presets only. RESET loads the original values into the
editor. SAVE confirms them. They have separate slots from Custom Bands.

Catalog v2 reads the 16-entry development v1 format in RAM and adds the
nine defaults. The next explicit save writes v2 to the inactive sector.

## Cal Profiles

Open Calibrate > Cal Profiles. PAGE cycles through two pages of eight
named slots and the six original 2.0 slots. The latter are read-only in
this manager. Classic Calibrate still manages its own slots. Select an
empty row, name it and enter any valid start and stop, independent of the
current band. START guides OPEN, SHORT and 50 ohm LOAD. Completing LOAD
commits an S11 profile. Connect the ports for THRU to enable S21, or SKIP.
RECAL replaces a profile after confirmation and a successful OSL save.
DELETE requires confirmation. USE selects a compatible stored profile
until AUTO, a new calibration or restart. Profiles assume the same cables,
adapters and reference plane. Firmware cannot check those for you.

0x0808E000 through 0x080CDFFF holds 16 pairs of 8 KiB. Each copy includes
a name, a native 201-point single-precision record and the versioned header.
Delete commits an empty copy. A failed replacement leaves the previous
committed copy available. This redundancy applies to named storage only.
The six 2.0 slots stay in place, checked against their original checksum,
solved flags, frequency grid and finite terms. No write-back is needed.
No calibration with invalid tracking or missing standards can be recalled.

## Automatic selection

The status bar shows A followed by the automatically selected name, M
for an explicit selection, or NO CAL. The most specific range that covers
both endpoints wins. On a tie prefer named profiles, then the first slot.
A manual preference applies only while compatible. A different band
can use another profile automatically. A PORT 2 sweep requires THRU.
For wide PORT 2 plots the requested window is tried first and any fallback
is clipped to coverage. No edge extrapolation. Tune checks the actual
frequency on every move. Classic bands can lose some surrounding margin
when the closest calibration stops at their edges.

Example: measure and save SHOP over 450-512 MHz. Save UHF SITE over
470-490 MHz with a target of 480 MHz. Expect A SHOP. Add an OSL-only
469-491 MHz FIELD profile. Expect A FIELD on S11 and A SHOP on Loss /
Gain if SHOP also has THRU.

## Analyzer

Choose Advanced > Analyzer. TR 1 and TR 2 each cycle through SWR, return
loss in dB, R + jX in ohms and Smith. Both plots use the same live S11
sweep. The selected 50 or 75 ohm reference applies to SWR, return loss and
Smith. Calibration still uses a 50 ohm LOAD. The plots show 101 positions
from 201 samples. SWR uses a 1 to 5 scale, return loss 0 to 40 dB and R
and X -150 to +150 ohms. Curves clip at the border. Read the selected
marker value in the header. Very high SWR follows the classic HI limit.

Tap A / B or press the center key to select a marker. Tap a trace to
position it, or use the arrow keys to move one displayed point. Smith
uses the closest plotted point. RANGE edits a temporary sweep. Check
for NO CAL after APPLY. BACK restores the selected band. The normal
Antenna Check and single charts are still on their original menus.
