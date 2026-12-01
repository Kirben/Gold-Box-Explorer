# C64 Hillsfar resources

The original 1.0 and 1.2 disk sets in the local platform audit were used. Plain
extracted filenames and the corresponding .PRG aliases are accepted.

## Quest banks Q1-Q9, QA-QC

The PRG load address is $2000; the interpreter uses the relocated state/code
area at $0400 and the message directory at $0600. Unlike DOS/Amiga Q*.BIN,
there is no leading message-directory offset word. The first state pointer
also marks the end of the state directory. Pointers and word operands are
little endian. Native addresses and physical file offsets are shown separately.

Original H0 1.0 evidence (addresses in its $1400 load image):

* $43DE selects the state from $0400/$0401; $43F6 fetches the next opcode.
* $441C is the 34-entry opcode table, with handler low/high bytes at
  $443E/$4460. The common names/operand widths match the existing quest reader;
  DOS-specific character addresses and alternate-interpreter descriptions are
  not applied to the C64 listing.
* $47CA fetches the print operand and resolves its pointer from $0600/$0601.
* $2B16 expands the native dictionary at $2463/$2473. It is different from
  DOS: leading symbols are ` EATONSRIHLMCUDG`, with a 128-byte trailing table.
* $2BB5 applies control 3 to text colour, $2BBE applies control 2 to the
  character-bank bits, and $2BC7 handles control $10 as a wait. Column/padding
  controls and line breaks are preserved in the listing.

Some message pointers share suffixes of other messages. They terminate at the
native zero byte, rather than being truncated at the next directory pointer.
Trailing $FF code-area padding is omitted after retaining the first final
conditional-return opcode. All 24 original quest file instances decode.

## Character screens and sheets

DX, WF, WC, WT, WM, CW, A1, PX, FG and MS have a screen prefix consisting of
2048 character bytes, 1000 screen codes and 1000 colour-RAM bytes. H0 $34F0
copies the screen and colour sections to $CC00/$D800; $37A5 copies the character
section to $D000. Each gets an assembled 320x200 preview and a monochrome
256-character sheet. GC is a standalone 2048-byte character set and gets the
sheet only. The classifier checks supported filenames, load addresses and
known file sizes, rather than treating arbitrary native programs as pictures.

Caller-specific palette and mode selection is now applied. H0 $1D99 disables
multicolour for DX. C0 $5464 does the same for FG and GC+CG/MG/TG guild screens.
A0 $5F9E sets A1's shared colours to 5/9, F0 $542C sets F1 to 12/2, and CG0
$543B sets CG1 to 9/11. Other screens inherit H0 $1983's 9/12. These are code
settings, not palette bytes in the image bank. The longer 1.2 WF/WC/WM files
retain the prefix consumed by the original screen-copy routines; excess loaded
memory is not silently interpreted as additional pictures.

CG1 also contains sprites at offset 4096. CG0 $543B selects five sprites with
their original coordinates, priority, colours and multicolour mask. $528B
changes three pointers through three blink phases. All three assembled creation
screens are shown, with sprite coordinates translated from VIC border space.

## Native minigame layouts

All offsets in this table exclude the two-byte PRG load address. Originals
1.0 and 1.2 have been checked.

| Bank | Native decoded layout | Original routine |
| --- | --- | --- |
| C1 | 12 sprite components, then 128 shared characters at +768; remaining runtime/world data | C0 copies B100 to D800, B400 to D000 |
| C2-C5 | 128 private glyphs at +0, 65 six-by-six code blocks at +1024, colour blocks at +3364 | C0 $6190 sets pointers 9400/9D24; shared glyphs from C1 |
| F1 | Fighting UI and its character sheet | F0 $542C |
| F2 | 16 figures, each four black hires sprites above four coloured sprites, assembled 48x42 | F0 $54A3/$5585; shared 2/15, individual 7/6 |
| F3-F6 | 28 six-by-six code/colour pictures, 72 bytes each; 256-glyph charset at +2048 | F0 $5599; raster palettes at $557D: 10/2, 12/2, 5/2, 12/6 |
| L1 | 256 two-by-two interleaved code/colour tiles at +2048; 40 sprites at +4096 | L0 $617C, palettes and layered lock/pick states at $5859, $58A4, $5EC0, $603B, $608C, $60EA |
| M1 | Maze hardware sprite pairs in the E000-FFFF bank | M0 $648A/$6E68; shared 12/2, individual 14 |
| M2 | Three 666-byte sets, each 37 three-by-three code/colour tiles, following 2048 glyph bytes | M0 $6E16/$7F65; shared 15/12, 9/5, 11/6 |
| E1 | Two 320x72 UI layouts sharing the first charset; defeat screen at +4096; 64 eight-by-eight pictures at +8192; picture charset at +16384 | E0 $5284/$6A80/$6D46/$5F38; bottom raster 5/9; defeat background 5 and shared 12/0 |
| E2 | 16 six-sprite horse/rider poses, 48x30; four native rider colours and four horse colours; remaining paired obstacle components | E0 $5DE0/$5EAF and colour tables $5E66/$5E6F |
| WS | Eight-layer tavern figure, 48x42, shared colours 15/10 and individual 7 | C0 $505C/$50FF |
| A2 | 115 sprite components; 128 per-sprite colours at +7392; assembled target poses from every A0 target-script graph | A0 $65E2/$6657/$6866; shared colours 1/10 |

For A2, the reader follows all ten stage scripts for all three target actors,
including both outcomes of conditional/random branches. The 17 distinct target
poses use their native per-actor mode flags, sprite priorities and per-sprite
colour table. Components are additionally exposed in both hardware bit modes;
this does not assert that every component/mode combination is used by gameplay.
The last bytes of A2 are a colour table and marker, not extra sprites.

Character sheets expose glyphs even when no picture block references them.
Native object motion, full minigame simulation and timed scene playback are not
part of the static galleries.

## Original-routine execution checks

The original F0 $5599, E0 $5F38, M0 $7F65 and L0 $617C routines were executed
in a 6502 interpreter. Their code/colour writes matched the decoded block
layouts. F0's hardware sprite initialisation and pointer selector, and E0's
horse/rider setup and pose selector, were also executed. All 16 fighting and
16 horse/rider frames checked have identical RGBA hashes when assembled from
the original resulting VIC registers and sprite pointers.

Executing A0's original $65E2/$6657 paths for all ten stages confirmed the
target pointer pairs, mode flags and colours. Graph traversal also retains the
blank pose independently of the executed paths. These checks use a test-only
6502 interpreter; the application decoders have no emulator dependency.

CG0 $543B was executed with RAM-under-I/O banking, its CG1 file load supplied,
and the original charset/screen/colour-copy routines intact. Rasterising the
resulting screen and five hardware sprites gives RGBA FNV-1a
`69dc9284b27f4beb`, identical to the viewer's first creation frame.

The final original-file sweep covers 95 quest/image instances across both
releases without decoder failures. Synthetic regression checks cover native
picture offsets, sprite priority, signed/control text, archery graph traversal,
colour lookup and malformed/truncated files. All 27 test groups pass in both
MSVC x64 and x86 Release builds.

Existing T0/T1 title assembly, CR credits, H0 audio inspection and character
record inspection remain available.

## Scope

The former undecoded standalone graphics families now have galleries. Native
programs A0/C0/CG0/E0/F0/H0/L0/M0/P0/Z0 and boot helpers remain programs; they
are not blanket-dispatched as pictures. This does not claim to decompile their
code or interpret all runtime data fields, nor to implement full SID playback.
DOS/Amiga quest decoding remains unchanged.
