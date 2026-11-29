# Dictionary API spike

An experiment, not product code. It asks whether the dictionary tab could show
entries natively from Christian Steinert's dictionary API
(`https://dictionary.christian-steinert.de/backend/api`, spec at
`/backend/openapi.yaml`) instead of embedding his web page. No dictionary text is
stored in this repository.

Inputs (download them yourself, outside the repository):

- botok-data `words/uncompound_lexicon.tsv` (github.com/Esukhia/botok-data)
- two Derge volumes, public domain (github.com/Esukhia/derge-kangyur `text/045_མདོ་སྡེ།_ཀ.txt`,
  github.com/Esukhia/derge-tengyur, the first `དབུ་མ` volume)

```sh
cargo build --release -p ttime-cli -p ttime-ffi
# coverage, our EWTS keys against the site's, latency, entry shape (about 80 requests, spaced out)
python3 -I probe.py ../../target/release/ttime-cli uncompound_lexicon.tsv kangyur.txt tengyur.txt > report.json
# draw one entry natively, to see what a panel would look like
swiftc -O -import-objc-header ../../crates/ttime-ffi/include/ttime.h \
    render.swift ../../target/release/libttime_ffi.a -o render
./render "byang chub sems dpa'" out.png
```

Results and caveats: `docs/reference/dictionary-api-spike.md`.
