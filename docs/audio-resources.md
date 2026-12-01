# Audio resource inspection

Audio files use the existing record list and details panel. Mono samples with
a verified stored rate enable **Export Selected Sample as WAV**. Scores,
instrument definitions and executable players are distinguished from PCM;
recognizing a player does not mean its code is executed or its output rendered.

## DOS

* `MUSIC.DAX`: GLBR instrument directories, SLBR song/voice directories,
  tempo/volume fields, notes, rests, duration flags and driver controls.
  Covers Buck Rogers, Pools, Death Knights, Gateway and Treasures.
* Standalone `.SMS` GLBR banks, including Pools' `P1.SMS` and `P3.SMS`:
  the same instrument/song/event decoder, with offsets relative to the file.
  These are bank inspections, not rendered audio or MIDI exports.
* Secret's `SOUND.DAX`: the same GLBR/SLBR family, with its executable driver
  separated from its score. `SndLoad.LoadSound` loads records 1 and 2;
  `PlaySound(0)` starts the introduction.
* Champions/Death Knights `SOUND.DAX`: introduction score header and events,
  channel running status, instrument changes, note on/off, pitch bend,
  delays and end/loop commands. This is not sampled sound. Champions'
  `Intro` calls `LoadSound(1,2)` and `PlaySound(2)`. The matching file in
  Death Knights is not evidence of the same active gameplay caller.
* `MIDI.DAX`: native driver records and their jump tables. The original
  Champions `SndLoad.LoadMidiDriver` selects sound mode + 1. `sndload.asm`
  dispatches AH=0 tick, 1 start, 2 stop, with PIT reload $5555.
* `.AD`: AIL bank/patch indices, definition offsets, lengths and bytes.
  Verified against Dark Queen `c/sounddrv/sound.c`, `TimbreEntry` and
  `timbre_find`. The directory ends with a two-byte $FFFF key, not a full
  six-byte index record.
* AdLib `.BNK`: named instruments and native 30-byte FM definitions.
* `.ADV`: Miles driver copyright and function/entry directories. These are
  DOS executables, not interchangeable sound samples.
* `SOUND.COM`, `IBMSND.COM/EXE`, `SND.COM`, `NOSOUND.COM`: driver inspection;
  KERN resident interfaces are identified separately from GLBR music drivers.
* PC-98 `MSCDRV.EXE`: executable identification only; its internal music
  tables and hardware interface are not yet decoded.
* Existing XMI-to-MIDI, VOC and SOUNDS.GLB sample export remain available.
  See [ZOUNDS notes](zounds.md) for that bank's different DOS sample path.

The GLBR/SLBR implementation shares the previously traced Buck Rogers
driver decoder. Unnamed instrument bytes retain their native interpretation;
they are not labelled with guessed General MIDI instrument names.

## Amiga

* Extensionless `FORM 8SVX`, `.8SVX`: VHDR, NAME/ANNO, sample data, repeat
  parameters and signed PCM conversion. Uncompressed and Fibonacci-delta
  mono samples export to WAV. Multi-octave/stereo instruments remain metadata
  views rather than being flattened into misleading mono exports.
* `FORM SMUS`, `.smu/.smus`: score headers, instrument references and per-track
  two-byte musical events, with original offsets and command values.
* `FORM INST`: pitch, volume and sample references.
* `soundData`: concatenated named instrument/sample definitions, including
  the original SSI files' omitted odd-chunk padding. `periodTable` exposes
  its big-endian longword entries without inventing a playback rate.
* `.SLB` (CURSE, SECRET, GateWay, MUSIC): song and voice directories, tempo,
  volume and track events.
* MaxTrax `.MX` (pod.mx, SECRET.MX, DQK.MX): score events, time fields,
  patch/tuning/volume information, octave counts, attack/sustain lengths,
  envelope segments and PCM boundaries. These samples have note-dependent
  pitch, so no single fixed-rate WAV is assigned.
* Supported extensionless Hunk programs are scanned for embedded IFF audio.
  Champions contains embedded forms. Programs with no self-describing audio
  show that limitation explicitly; arbitrary data is not treated as samples.
* Pool's verified 459,028-byte `program` layout additionally exposes six
  music selectors, order lists, all 127 compact blocks and their note/control
  events, ten envelopes, twelve sample descriptors and fifteen sound effects.
  Labels/triggers and physical offsets come from the existing port's original
  code audit (`docs/amiga-game-music.txt`, `docs/amiga-intro-music.txt`,
  `AmiSfx.LoadProgram`, `scripts/amisfx.py`, `scripts/amiplayer/sequence.py`).
  Its music and effect pointer ranges and tune map are validated before use.
  Effect WAV exports are one pass through the waveform at its initial PAL
  pitch, explicitly excluding the complete pitch/envelope/repeat behaviour.

The compressed Countdown `game` files in the disk extraction are not Hunk
programs yet. Their external `sound` directories are decoded; the packed
executables themselves are not unpacked by this viewer.

Format references:

* [Commodore IFF 8SVX documentation](https://amigadev.elowar.com/read/ADCD_2.1/Devices_Manual_guide/node02C9.html)
* [Fibonacci-delta definition](https://amigadev.elowar.com/read/ADCD_2.1/Devices_Manual_guide/node02D6.html)
* [Commodore/EA IFF standard, including SMUS](https://amiga.net.au/files/Tech_Amiga/Commodore_EA_IFF_85_Standard.pdf)
* [ScummVM MaxTrax loader and event layout](https://github.com/scummvm/scummvm/blob/master/audio/mods/maxtrax.cpp)

The MaxTrax reader is an independent disk-structure decoder, not a copied
or linked ScummVM synthesizer.

## Commodore 64

* `MUSIC.PRG`, `MDRIVER.PRG`, `SOUNDFX.PRG`: disk load addresses, native JMP
  targets, code/data sizes and verified three-voice selector tables.
* Pool's separate data bank has thirteen music selectors (12 is the intro)
  and twelve effect selectors. Native evidence is INIT $0D4A/$0D57 and the
  replay entries $BA03/$BA00, previously traced in the Pool port.
* Later combined players expose tables only when the header's runtime bank
  address and first sequence establish an exact directory boundary. Music
  and effects use different code-entry offsets ($10 versus $13); disk load
  prefixes must not be mistaken for runtime relocation addresses.
* `.SID` PSID/RSID headers expose title, author, songs and replay addresses.

* Hillsfar `H0`/`H0.PRG`: the separate SID player at $30FE, its three
  descriptors at $178C, inline voice events and native frequency words.
  Controls are verified against the original $3286 decoder: waveform,
  pulse width, ADSR, master volume, repeat counters/jumps, pitch modulation,
  tempo and direct frequency. Pointers to external banks are displayed,
  not followed into unrelated files or guessed as in-file offsets.

SID register synthesis, CPU execution and full Gold Box C64 sequence-command
decoding are not implemented here. Hillsfar's external title-bank data and
its Amiga embedded format still need separate tracing. The compressed DOS
Hillsfar executable also has no embedded audio-stream extractor yet.

## Verification and scope

Windows x64/x86 regression fixtures cover signed sample conversion, WAV
padding, Fibonacci nibble order, SMUS commands, malformed chunks, short AIL
terminators, driver entry tables, SID metadata, MaxTrax scores and Krynn
running status, alongside the existing Buck and ZOUNDS tests. Original banks
are exercised separately in the ignored `portable/out/audio-analysis` directory.

This provides data inspection, not a universal music player. Remaining native
player code and unverified embedded layouts are explicitly identified above;
no claim is made that every platform's audio can already be played or exported
as a complete recording.
