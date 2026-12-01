# Amiga fonts and pointer banks

The gallery recognizes CURSE.FON, GATEWAY.FON, SECRET.FON, POD.FON and GAME.FON
case-insensitively. The inspected Amiga files contain 768 bytes: 96 glyphs for
character codes $20-$7F, eight scanlines per glyph, most significant bit at the
left. They use the existing font sheet and individual-character gallery. DOS
GAME.FON still accepts its 1152-byte base and 1536-byte extended 8x12 layouts.

POINTERS.DAA has a distinct format from the compressed DAA picture archives.
Each ten-byte big-endian directory entry contains a four-byte image offset,
two signed hotspot coordinates, and a two-byte height. The first image offset
also gives the directory size. Images are 16 pixels wide, with a zero control
pair, two interleaved bitplane words per scanline, and a zero terminating pair.
Pen zero is transparent. The file supplies no RGB palette, so the gallery uses
explicitly labelled neutral preview colours for pens 1-3. Hotspots are retained
in the frame labels; no directional/function names are inferred.

Validated originals: both English and German Countdown pointer banks,
Champions, and both Death Knights disk copies (12 entries each), plus the six
font instances in Curse, Dark Queen, Gateway, Pools and Secret. Tests cover
plane order, transparency, signed hotspots, truncated sprites and font origins.

GLOBALS.DAA remains compressed runtime data, not a picture bank; it is not
routed through this gallery. Native Amiga .font descriptors and their
extensionless diskfont files are also separate formats and remain unsupported.
