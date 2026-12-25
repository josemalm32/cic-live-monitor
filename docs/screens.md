# The screens file

`screens.txt` replaces the pages of the graphic view, the BMW lists, or both. The
[screen editor](https://josemalm32.github.io/cic-live-monitor/editor.html) writes it, and it can also be written by hand.

The file goes to `CFW_DATA/n57-monitor/screens.txt` on the USB drive. **Settings > Import screens from USB** checks it and keeps
a copy in the CIC. A file with an error changes nothing: Settings shows the line and the reason. **Back to the standard
screens** deletes the copy.

```text
LIVESCREENS 1
alert coolant 110
page "Track"
gauge rpm 0 0 4 5 min=0 max=5000 z1=3500 z2=4500
number oil 4 0 2 2 color=ff5a5a
bar boost 4 2 4 2 min=0 max=2.5
chart rpm,boost,oil 8 0 4 5
text "My car" 4 4 4 1
shift rpm 0 5 12 1 max=5000
stock engine
list "Summary"
value rpm
value coolant
```

## Lines

The first line is always `LIVESCREENS 1`. `#` starts a comment. The file has at most 16 KB.

| Line | Meaning |
| --- | --- |
| `page "title"` | A page of the graphic view. The elements that follow belong to it. Up to 8 pages, titles of 23 ASCII characters |
| `stock drive`, `engine`, `dpf` or `charts` | A standard page, in this place |
| `list "title"` | A BMW list, titles of 47 bytes in UTF-8. Up to 6 lists |
| `value signal` | A value of the list. Up to 20 |
| `alert coolant`, `oil` or `boost`, and a number | Personal alert, copied to the settings on import. 0 turns it off |

Without any page the standard pages stay, and the same goes for the lists. Fault codes and Settings are always there.

## Elements

`element signal column row width height options`. A page is a grid of 12 columns and 6 rows, counted from 0. Elements cannot
overlap. A page takes up to 12.

| Element | Smallest size | Options | Per page |
| --- | --- | --- | --- |
| `gauge` | 3 x 3 | `min` `max` `z1` `z2` `color` | 2 |
| `number` | 2 x 1 | `color` | |
| `bar` | 2 x 1 | `min` `max` `color` | |
| `shift` (shift lights) | 3 x 1 | `min` `max` `z1` `z2` `color` | 1 |
| `chart`, one to three signals with commas | 4 x 2 | `color` of the first | 1 |
| `text "words"` | 1 x 1 | `color` | |

- `min` and `max` are the scale, in the unit on screen; power is always in kW. `min` needs `max`.
- `z1` and `z2` are where the middle and the high colour start. They go together and need `max`.
- `color` is `RRGGBB`.

## Signals

`rpm` `coolant` `oil` `map` `baro` `torque` `boost_target` `rail` `rail_target` `iat` `maf` `injection` `egt` `egt_dpf`
`dpf_diff` `soot` `ash` `regen` `regen_distance` `pedal` `corr1` to `corr6` `ignition` `lambda1` `lambda2` `throttle`
`wastegate` `fuel_low` `boost` `power`

The [CSV log](../README.md#csv-log) table describes them. A signal that the engine does not give shows `--` and is not requested.
The file only chooses among these signals: it cannot define requests to the car.
