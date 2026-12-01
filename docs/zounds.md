# DOS ZOUNDS.DAX

Verified against the original Pascal sources under `C:/src/pools-of-darkness/src`,
`C:/src/gateway-to-the-savage-frontier/src` and
`C:/src/treasures-of-the-savage-frontier/src`, and their installed DOS banks.
These are sampled sound banks, not musical note-command streams.

## Loader and commands

`GameInit.LoadSoundDefs` and `SoundDrv.SoundCommand` establish the numbering:

* Pools and Treasures: DAX records 1–11 correspond to commands 2–12.
* Gateway: records 2,4,5,7,8,9,10,11,12 correspond directly to commands.
  Commands 3 and 6 are redirected to 9.
* Pools uses an identity `GDConsts.soundIds` table. Treasures' table starts
  at 2: `soundIds[8]` means command 10, not command 8.
* Commands outside 2–12 do not select samples in these SoundCommand routines.

The KERN driver is called through INT 66h: AX=$0688 submits a DS:SI block;
AX=$0689 polls busy status. The 12-byte block has the far sample pointer at
0, length at 4, driver workspace at 6, and playback rate at 10. Pools names
the last field bufferSize, but the original IBMSND.COM handler uses it as
the divisor of the 1,193,180 Hz timer clock. Pools and Treasures set 9000 Hz.
Gateway's `GDConsts.soundSampleRates` supplies each command's rate.

## Verified fixed gameplay callers

Labels below describe use, not necessarily SSI asset names.

| Command | Use | Original caller |
|---|---|---|
| 2 | Generic spell flight | Magic: default flight cue |
| 4 | Animated effect message, Gateway only | CharHlp.PrintNameStringAnim |
| 5 | Creature downed | CbtMap.CreatureDowned |
| 6 | Animated effect message, Pools/Treasures | CharHlp.PrintNameStringAnim |
| 7 | Hit or helpless defender | CbtActs attack paths |
| 8 | Lightning flight | Magic: spell 51 |
| 9 | Miss, thrown/fallback missiles, non-animated effect message | CbtActs, CharHlp |
| 10 | Footsteps | Explore movement; CbtActs combat movement |
| 11 | Fireball/explosion | Magic flight and ScatterCombatIcon callers |
| 12 | Arrow/quarrel flight | CbtActs.AnimateMissile |

For Pools/Treasures commands 3 and 4, no fixed gameplay caller was verified;
this does not establish that they are unused. Treasures EclVm also calls
Music.SendSoundCommand with a dynamic argument. Gateway EclVm native service
$3201 requests sound for arguments below $80 and music for higher values.

Useful anchors: Pools CbtActs 424/773/821/838/1284, CharHlp 1416/1418,
Magic 1003–1018; Gateway CbtActs 505/908/956/974/1517, CharHlp 1379/1381,
Magic 635–638, EclVm 1710; Treasures CbtActs 430/762/809/826/1274,
CharHlp 1342/1344, Magic 1016, EclVm 1596.

## Retained Amiga containers

Most Pools and Treasures records are FORM/8SVX files XORed bytewise with $80.
The viewer validates chunk boundaries and exposes NAME, ANNO, VHDR and BODY
metadata. Embedded rates and repeat counts are asset metadata, not DOS
playback settings. Record 4 is raw; Treasures record 9 is also raw and differs
from Pools. Gateway's bank is raw unsigned sample data.

The Pascal loader submits the entire decoded record. Pools IBMSND.COM $030B
calls $03A4 (block amplitude normalization) and $0407 (speaker pulse conversion)
over the whole buffer; neither parses IFF. Thus exporting only an 8SVX BODY
would not reproduce that driver's exact output. This viewer adds metadata,
not playback or an inaccurately labelled WAV export.

Bank profiles are recognized by all directory IDs and decoded record lengths.
This is structural identification, not a cryptographic content fingerprint.
Unknown layouts retain asset inspection without assigning gameplay mappings.
