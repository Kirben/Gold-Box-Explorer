# Later COM.PREP overlays

The remaining `Unsupported C64 cursor constructor` errors were dispatch errors.
The image reader assumed Pool of Radiance's 4118-byte program layout for all
files named COM.PREP.PRG. The four later games have different combat setup
programs; they now use the native-program information viewer. This identifies
the program and its setup behaviour, rather than inventing cursor artwork or
claiming to disassemble the whole overlay.

Original files were traced with da65 from the extracted game disks in
`portable/out/c64-later-audit`. Addresses below use the relocated $0800 base,
not the PRG disk prefix.

| Game | File bytes | Disk prefix | Setup entry | SHA-256 prefix |
| --- | ---: | --- | --- | --- |
| Champions of Krynn | 4460 | $4000 | $1623 | b5ca18ddaba0954b |
| Curse of the Azure Bonds | 4575 | $3000 | $15E7 | e0fb13a4448c708c |
| Gateway to the Savage Frontier | 4616 | $3000 | $15FD | edbf6ae54fc64c31 |
| Gateway, disk 8 variant | 4675 | $3000 | $16A2 | e698eb91b89b1ae9 |
| Secret of the Silver Blades | 4602 | $4000 | $164C | 6b237a372226f2c4 |

Each listed setup clears $7E79, $D02E, $D010, $D000 and $D001, writes $80
to sprite priority register $D01B and $78 to sprite pointer $CFFF, calls its
resident display routine and configures a transfer through $7F0C-$7F0F.
This is not Pool's sprite construction loop at $149B-$14C0.

Pool's program clears $E280-$E2BE, fills an initial portion and repeats the
three-byte mask at $14EF. Its existing two-frame visual path is preserved.
The later programs' sprite selection is not proof of where their cursor image
is originally built; that source remains a separate tracing task.

Detection checks filename, exact supported file size, disk prefix and native
entry signature. It does not label arbitrary or truncated PRGs as verified code.
Regression fixtures cover each supported layout, truncation/signature rejection,
and preservation of Pool's visual path. Original disk copies are also checked
through the public record dispatch after rebuilding.
