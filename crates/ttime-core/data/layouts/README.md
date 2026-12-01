# Direct-layout tables

Tab-separated tables used by positional Tibetan and Dzongkha schemes.

Columns: `key`, `layer`, `output` (UTF-8). Comment lines start with `#`.
A header row `key\tlayer\toutput` is optional. Keys are ISO positions (`E00`,
`D01`, …). Layers are `base`, `shift`, `option`, `option-shift`, `caps`,
`caps-shift`. A missing row is a blank key.

Shipped files are compiled into `ttime-core`. A custom layout is the same
format, loaded unsigned with `LayoutTable::from_path` /
`Composer::set_custom_layout` (settings spelling `user:<path>`). Signing of
user tables is not required yet.

| File | Scheme |
|---|---|
| `otani.tsv` | Apple Tibetan – Otani (CLDR) |
| `qwerty.tsv` | Apple Tibetan – QWERTY (CLDR) |
| `dzongkha.tsv` | Dzongkha 2009 (`symbols/bt`) |
| `prc.tsv` | Tibetan – PRC (`symbols/cn` / tib) |
| `prc-ascii.tsv` | PRC with ASCII numerals on the number row |

Each file's header names its source and licence; `NOTICE` records the verification
status.
