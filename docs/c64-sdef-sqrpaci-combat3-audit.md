# C64 FSDEF, SQRPACI01 and COMBAT3 classification

The user named SDEF.PRG. The matching file in the inspected releases is
**FSDEF.PRG**, from Curse of the Azure Bonds disk 6. No separate SDEF.PRG was
found in the extracted multi-game audit. Conclusions below refer to FSDEF.
Original files were not changed. The classification audit was initially
read-only; the FSDEF gallery implementation is described below.

## Summary

| File | Payload | Classification | Useful display |
| --- | ---: | --- | --- |
| Curse FSDEF.PRG | 2048 bytes | 32 native hardware-sprite records | Ending fireworks sprite gallery; original FINAL also provides placement, colours and sequences |
| Pool SQRPACI01.PRG | 1024 bytes | Mixed resident combat code, constants and runtime workspace | Code/section information; no verified standalone picture bank |
| Pool COMBAT3.PRG | 63 bytes | Resident gameplay/input tables, no executable code | Direction mapping, movement costs, Turn Undead thresholds |

PRG disk load prefixes are not necessarily the destination used by the game.
Native loaders supply the addresses below.

## FSDEF.PRG: Curse ending sprites

SHA-256 begins `00926edf3f6d5b9c`; file size 2050 including the PRG prefix.
Its disk prefix is $3000. The original FINAL is a native program running at
$0800, not the Pool ending data format.

* FINAL $0870 puts the filename pointer $088E in the loader operands and calls
  the loader at $3159 with A=5 (filename length), X=0, Y=$12. Thus FSDEF is
  loaded at $1200.
* FINAL $0893 copies eight pages from $1200-$19FF into RAM $D800-$DFFF,
  surrounding the copy with $3C6E/$3C75 banking helpers.
* $0924 selects sprite pointers through the table at $094A and adds $5F.
  A frame number of 1 therefore selects pointer $60, or $D800 in the $C000 VIC
  bank. All frames fit 32 records of 64 bytes: 63 bitmap bytes plus one byte
  ignored by VIC bitmap fetches, 24 pixels by 21 rows.
* The ending selects sprite colour at $D027 and later $D028-$D02A, changes
  multicolour mode at $0B9F, and sets shared sprite colours through $0B58.
  The routines reached via $0852/$0856 animate several firework patterns.
  A correct coloured/animated viewer should use these routines' settings,
  rather than assuming the last byte of each sprite is always its display
  colour. The 32 raw bitmaps themselves are directly displayable now that
  their layout is established.

This corrects the audit's earlier classification as an unidentified sparse
bitmask table. The apparent sparse masks are sprite pixels.

### Implemented gallery

FSDEF.PRG and its extensionless alias now use the existing C64 sprite renderer
and gallery. All 32 bitmap records appear first in physical order, with logical
sprite IDs 1-32. Mode and colour selections come from FINAL's launch, burst,
split-burst and colour-cycle tables. The 41 additional native palette variants
retain their original sprite IDs and have separate variant indices/captions.
No animation/Play sequence is claimed by this static sprite gallery.

The initial multicolour palette for frames 26-28 is 8/13/3 (shared/individual/
shared). Subsequent cycles are 4/14/14, 13/4/4 and 14/6/13. The held frame 28
also reflects the shared-register changes after each group. Hires colours for
21-24 cycle through 7/13/14/4; 29-32 use 1/7/13/14/4. Sprites 6 and 25 are not
referenced by the inspected ending tables and are explicitly captioned unused
monochrome previews. No colour/mode is inferred from their hardware padding.

Tests cover the 64-byte stride, high-resolution and doubled multicolour pixels,
transparent pen zero, palette variants, unused captions, extensionless dispatch,
invalid load prefixes and truncation. The original 2050-byte Curse bank opens
as 73 previews without skipped records. The decoder needs no FINAL companion.

## SQRPACI01.PRG: combat helpers and workspace

SHA-256 `c535999c4c3944d295dd040f37fcd0efefbdbd6bde0a7f09dbe87aef49d8ffda`.
All eight disk copies were compared and are identical.
File size 1026 including its unusual $1388 disk prefix. The runtime base is
$0400, as confirmed by executable calls into this resource.

* Payload +$000-$27F maps to $0400-$067F and contains tables/workspace, not
  an ordinary picture header. COM.PREP $13C6-$13FA rewrites $0400-$041A with
  combat terrain passability values. COMBAT $0E78 indexes that table after
  the terrain lookup at $C01B. COM.PREP also reads/writes formation workspace
  at $0610-$061B. The initial byte patterns must not be treated as pictures
  merely because they can be plotted as bits.
* At payload +$280 / runtime $0680 there is actual 6502 code. COMBAT $1A20
  calls it directly. The helper tests a thief/backstab condition and facing;
  $06A8 derives the multiplier from the thief level. $06E1 applies it.
* $06F0 selects the lowest eligible undead level from the combat target list,
  storing the type/index in $2B75/$2B76. COMBAT's turning loop calls this helper.
* $072E, $0764, $076D, $0776, $078B and $07E4 implement combat effect dispatch
  and cleanup paths. Calls to these entry points are present in COMBAT.
  The last 384 bytes include these routines and their small embedded constants;
  they are not all bitmap or all uninterrupted instruction bytes.

The existing reconstruction tree agrees on runtime base $0400 and these entry
points, but the original binary and callers were checked independently. Its
structural disassembly is not proof that every byte labelled CODE is executable.
The previous viewer audit's data-only description was incorrect. There is no
verified native picture gallery to add for this file; a code/workspace summary
would be appropriate.

## COMBAT3.PRG: input, movement and turning constants

SHA-256 `8c098576305cde6e0d966a0197daf6214080b429a280ba6a64835d8521313074`.
File size 65 including its $1000 disk prefix. INIT $0939 calls $0A0B
with X=9. That routine uses the filename and load-address tables at
$0A79/$0A83/$0A8D/$0A97/$0AA1. Entry 9 names COMBAT3 and loads it at $7AC0.

| Physical payload range | Runtime | Meaning and consumers |
| --- | --- | --- |
| +$00-$0F | $7AC0-$7ACF | 16-entry active-low joystick/direction nibble mapping; $80 means no valid direction. COMBAT $0E5E and $1D92 index it while processing movement/aiming input. |
| +$10-$17 | $7AD0-$7AD7 | Eight doubled movement costs, 2 for cardinal directions and 3 for diagonals. COMBAT $0ECE subtracts the selected cost. |
| +$18-$24 | $7AD8-$7AE4 | Minimum cleric level for undead-level indices 1-13. Indexed from base $7AD7 in COMBAT $2556. |
| +$25-$31 | $7AE5-$7AF1 | Level at which the turning-roll progression starts. Indexed from base $7AE4 at $252B. |
| +$32-$3E | $7AF2-$7AFE | Base d20 turning thresholds. Indexed from base $7AF1 at $2546, then reduced by three per additional cleric level. |

The latter three tables use one-based undead indices; their base-minus-one
addresses overlap the preceding table's last byte. Index zero is not an extra
record. The actual physical ranges above account for all 63 payload bytes.

Direction values are N=0, NE=1, E=2, SE=3, S=4, SW=5, W=6, NW=7. Input nibble
$E maps to N, $D to S, $B to W, $7 to E; diagonals combine active-low bits.

The turning code at $252B-$2579 and target selection at SQRPACI01 $06F0
establish the table's purpose. PC v1.1 CbtActs.CombatTurnUndead and
GDConsts.turnTable provide a semantic cross-check, not a reason to overwrite
the C64 thresholds or assume every C64 undead index has the same species label.
This file has no sprites, text strings or executable routine to decode.

## Evidence locations

Original extracted files are under `portable/out/c64-later-audit/` for
`pool_of_radiance` and `curse_of_the_azure_bonds`. The disposable native
disassemblies for this audit are in `portable/out/c64-three-file-trace/`.
Reference names were checked against
`C:/src/pool-of-radiance-c64-orig/reference/pc-v11/src/cbtacts.pas` and the
reconstruction's manifest, with its classification kept separate from native
consumer evidence.
