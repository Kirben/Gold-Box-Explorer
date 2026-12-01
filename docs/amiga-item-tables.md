# Amiga standalone item tables

ITEMS and ITEMS.DAT contain 128 base-item rows of 16 byte fields (some ITEMS
files have a two-byte header). The existing base-item decoder handles these.
When opening an Amiga ITEMS.DAT beside ITEM.DAT, show the base table itself,
rather than redirecting to the definitions.

ITEM.DAT contains 254 definitions. Pools of Darkness uses 20 bytes per row;
Dark Queen of Krynn uses 18. These are distinct from the DOS layouts. Offsets:

| Field | Pools | Dark Queen |
| --- | --- | --- |
| Base item type | 0 | 0 |
| Name components, in displayed order | 4, 3, 2 | 3, 2, 1 |
| Weight, big-endian word | 10 | 4 |
| Value, big-endian word | 14 | 6 |
| Signed magic bonus | 5 | 8 |
| Signed saving throw bonus | 6 | 9 |
| Readied | 7 | 10 |
| Unidentified mask | 8 | 11 |
| Cursed | 9 | 12 |
| Quantity | 12 | 13 |
| Charges / first scroll spell | 16 | 14 |
| Effect / second scroll spell | 17 | 15 |
| Special / third scroll spell | 18 | 16 |

Unused/alignment bytes remain visible in the stored-byte field. The effect
and special bytes are shown numerically, without assigning unverified names.
Base-table fields are joined by the base-item type when the companion exists.
Definitions also open without a base table.

## Original-code evidence

Offsets below are relative to code hunk 0 in the inspected original releases.

Pools of Darkness v1.0: $1DD50 fills $13EC bytes (255 x 20), reads $13D8
bytes (254 x 20) into the table plus $14, and checks that read length. At
$100D2 and $100F8, item IDs are multiplied by $14; the $100EA copy transfers
$14 bytes to a runtime item's definition at +$2E. Runtime word accesses at
$19444 (+$38) and $22D8E (+$3C) agree with definition weight +10/value +14.

Dark Queen v1.0: $24BE2 fills $11EE bytes (255 x 18), reads $11DC bytes
(254 x 18) at table +$12. $11EB8/$11EDE multiply the ID by $12; $11ED0
copies $12 bytes to runtime definition +$28. Thus the first file row is ID 1,
and the last is ID 254, rather than the legacy viewer's zero-based labels.

The native name strings start at $38305 (Pools) and $3ECB5 (Dark Queen).
They agree with the shared name dictionary through their respective ends,
with native spelling overrides for Saphire, Electrical Immunity and Dark
Queen's Proof vs Poison. Pools ends at component 137; unknown codes stay
numeric. Dark Queen includes the longer dictionary through component 153.

## Dispatch and validation

The 5080-byte Pools definition layout is distinct. The 4572-byte Dark Queen
layout overlaps a DOS padded layout, so it requires native context: a sibling
768-byte GAME.FON or a GLIB ALWAYS.TLB. With no such evidence it retains DOS
interpretation; an isolated 4572-byte file cannot be reliably classified by
size alone.

All 11 audited original ITEM/ITEMS instances open, including both definitions
and nine base-table instances. Synthetic tests exercise both layouts, signed
bonuses, word byte order, IDs, optional companions and truncated input. Existing
DOS 17/18-byte item and companion behaviour is retained.
