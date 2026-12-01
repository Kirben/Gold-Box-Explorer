# Amiga wall assembly

The DAA-era games use DOS-style WALLDEF directories with native Amiga symbol
images in `8X8D*.DAA`. Treating the wall definitions as evidence for DOS tile
images loses the native palette and fails where no matching DOS bank exists.

Companion lookup now includes the current directory and the same game's
numbered/lettered disk siblings, including nested disk directories. Candidates
are ordered deterministically, with the matching local bank first. Duplicate
bank IDs are selected as whole banks rather than splicing individual tiles
from different copies. No game data files are modified or renamed.

Two native layouts are distinguished from the decoded assets:

* Countdown and Death Knights: four 64-symbol groups at ID, ID+20, ID+40,
  ID+60 form a 256-entry symbol space. No leading dummy tile is inserted.
* Champions: a shared 45-symbol bank (203), followed by 70-symbol sets;
  multipart wall definitions load ID*10+1, ID*10+2, etc. This uses the
  original one-based shared-symbol space.

The original Champions executable's `Load8x8Set` routine at physical file
offset `$305EA` passes transparency key 13 at `$30672`. DAA wall images now
clear that pen and preserve opaque pen 0. Other DAA picture/sprite transparency
is unchanged. This removes magenta strips from assembled walls.

Original Secret `LoadWallSet` at `$3C130` loads 780-byte wall slots, rebases
symbols and selects multipart symbol IDs at `$3C302`–`$3C33C`. Its ECL can
retain other wall slots: scripts 96–99 request `13,14,127`. An isolated wall
file therefore does not necessarily specify a complete three-slot scene.
Champions' native wall-loading loop at `$14A8C`–`$14B9C` follows the same
156-cell/five-piece-set structure. PC Pascal `View3D.LoadWallSet` and
`EclVm.EclLoadFiles` provide the corresponding names and slot semantics.

Missing symbol slots now remain transparent, as native drawing leaves the
destination untouched. A diagnostic stays visible in Record information and
the archive's unresolved IDs; the missing context is not painted as magenta
checkerboard artwork or filled with an unverified substitute bank.

Remaining standalone-preview limitations in the inspected original sets:

* Champions wall records 1,3,7,15,17,19,21 reference symbols outside the banks
  supplied by their own definitions. Complete appearance requires the other
  active wall slots; currently those references are diagnosed and left blank.
* Secret wall record 13 likewise needs additional/retained slot context.
* Gateway definitions 1,10,11,13 have no matching native symbol bank in the
  supplied Walls libraries. Shared symbols are shown, unavailable symbols
  remain blank, and the missing bank is identified explicitly.

Validation: all previously failing Countdown, Champions and Death Knights
wall files open. All 27 regression groups pass on Windows x64 and x86.
New fixtures exercise split-disk companions, both numbering schemes,
multipart/shared tiles, pen-13 transparency, opaque black and absent slots.
Native wall samples were rendered and inspected; the original game files
were not altered. The ignored `portable/out/amiga-wall-fix` directory contains
the native disassembly excerpts, bank inventory and rendered sample sheet.
