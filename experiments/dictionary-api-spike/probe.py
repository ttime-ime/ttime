"""Probe Christian Steinert's dictionary API: does it know the words in real text,
do our EWTS keys match its Wylie keys, how fast is it, and what does an entry
look like? Not product code. Standard library only.

    python3 -I probe.py TTIME_CLI WORDLIST.tsv TEXT.txt [TEXT.txt ...] > report.json

TTIME_CLI is a built ttime-cli (Unicode -> EWTS with --reverse). WORDLIST is
botok-data's uncompound_lexicon.tsv. Each TEXT is a Unicode Tibetan file
(Derge Kangyur/Tengyur volumes from Esukhia were used); a run of SAMPLE syllables
is taken from the middle of each. Requests are batched and spaced out.
"""

import json
import random
import re
import statistics
import subprocess
import sys
import time
import urllib.parse
import urllib.request

API = "https://dictionary.christian-steinert.de/backend/api"
UA = "dictionary-api-spike/0.1"
SAMPLE = 1500  # syllables per text
MAX_N = 4  # longest headword tried, in syllables
BATCH = 400  # terms per check-terms call
PAUSE = 1.0  # seconds between calls

TSHEG = "་"
LETTER = re.compile(r"[ཀ-ྼ]+")


def call(path, body=None):
    url = API + path
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request(url, data=data, headers={"User-Agent": UA})
    if data is not None:
        req.add_header("Content-Type", "application/json")
    t = time.monotonic()
    with urllib.request.urlopen(req, timeout=30) as r:
        raw = r.read()
    return json.loads(raw), time.monotonic() - t, len(raw)


def reverse(cli, terms):
    """Unicode terms (syllables joined by tsheg) -> EWTS, one per line."""
    out = subprocess.run(
        [cli, "--reverse"], input="\n".join(terms) + "\n", capture_output=True, text=True
    ).stdout.split("\n")
    return [s.strip() for s in out[: len(terms)]]


def segments(text):
    """Runs of syllables, broken at shad, page markers and anything not Tibetan."""
    text = re.sub(r"\[[^\]]*\]", "", text)  # [14a.2] folio markers
    text = re.sub(r"\s*\n\s*", "", text)  # lines break mid-word
    for chunk in re.split(r"[^ཀ-ྼ་]+", text):
        sylls = [s for s in chunk.split(TSHEG) if LETTER.fullmatch(s)]
        if sylls:
            yield sylls


def sample(path, rng):
    segs = list(segments(open(path, encoding="utf-8").read()))
    start = len(segs) // 2 + rng.randrange(len(segs) // 4)
    out, n = [], 0
    for seg in segs[start:]:
        out.append(seg)
        n += len(seg)
        if n >= SAMPLE:
            break
    return out


def check(keys):
    """The set of EWTS keys the dictionary has a headword for."""
    keys = sorted(set(k for k in keys if k))
    found = set()
    for i in range(0, len(keys), BATCH):
        part = keys[i : i + BATCH]
        ids, _, _ = call("/check-terms/bo", {str(j): k for j, k in enumerate(part)})
        found.update(part[int(j)] for j in ids)
        time.sleep(PAUSE)
    return found


VOWEL = re.compile(r"[aeiouAEIOU]")


def respell(key):
    """What a careful reverse converter would write, per syllable (probe-only
    approximations of three ttime-core reverse bugs):
    b'i -> ba'i (the vowel is on the a-chung suffix, not a root), la'ng -> la'ang,
    gans -> gnas and 'ads -> 'das (n+s and d+s are not suffix pairs),
    g.ya.ng -> g.yang (dot only after the prefix)."""
    out = []
    for s in key.split(" "):
        if "." in s:
            head, _, rest = s.partition(".")
            s = head + "." + rest.replace(".", "")
        m = re.fullmatch(r"([^aeiouAEIOU'.]+)'(.+)", s)
        if m:
            s = m.group(1) + "a'" + m.group(2)
        s = re.sub(r"(?<=[aeiou])'(ng|m)$", r"'a\1", s)
        m = re.fullmatch(r"([gdbm'])a([^aeiou'.]+?)([sd])", s)
        if (
            m
            and not (m.group(3) == "s" and m.group(2) in ("g", "ng", "b", "m"))
            and not (m.group(3) == "d" and m.group(2) in ("n", "r", "l"))
        ):
            s = m.group(1) + m.group(2) + "a" + m.group(3)
        out.append(s)
    return " ".join(out)


INFLECTION = re.compile(r"('i|'o|'is|'ang|'am|'ang|'u|r)$")


def stems(key):
    """Forms a lookup could fall back to: the key without a case particle."""
    if not INFLECTION.search(key):
        return []
    base = INFLECTION.sub("", key)
    return [base, base + "'"]


def main():
    cli, wordlist, texts = sys.argv[1], sys.argv[2], sys.argv[3:]
    rng = random.Random(1)
    report = {}

    # 1. Running text: every 1..MAX_N-syllable n-gram inside a segment.
    samples = {p: sample(p, rng) for p in texts}
    grams = set()
    for segs in samples.values():
        for seg in segs:
            for n in range(1, MAX_N + 1):
                for i in range(len(seg) - n + 1):
                    grams.add(TSHEG.join(seg[i : i + n]))
    grams = sorted(grams)
    ewts = dict(zip(grams, reverse(cli, grams), strict=True))
    found = check(ewts.values())

    # Alternate spellings for keys that missed, to find convention mismatches.
    alts = {}
    for k in ewts.values():
        if k in found:
            continue
        for alt in {k.replace("+", ""), k.replace("oM", "om"), k.replace("M", "m")} - {k}:
            alts.setdefault(alt, []).append(k)
    alt_found = check(alts)
    report["convention_misses"] = sorted({k for a in alt_found for k in alts[a]})[:50]

    # Why the rest missed: our converter's spelling, or an inflected form.
    missed = [k for k in set(ewts.values()) if k and k not in found]
    fixed = {k: respell(k) for k in missed}
    fixed_found = check(v for k, v in fixed.items() if v != k)
    tries = {k: stems(fixed[k]) for k in missed}
    stem_found = check(s for v in tries.values() for s in v)

    def why(k):
        if k in found:
            return "hit"
        if fixed[k] != k and fixed[k] in fixed_found:
            return "converter"
        if any(s in stem_found for s in tries[k]):
            return "inflected"
        return "miss"

    per_text = {}
    for path, segs in samples.items():
        total = single = in_word = 0
        words = []
        for seg in segs:
            total += len(seg)
            single += sum(ewts[s] in found for s in seg)
            # Greedy longest match: how much of the text sits in a 2+ syllable headword?
            i = 0
            while i < len(seg):
                for n in range(min(MAX_N, len(seg) - i), 1, -1):
                    if ewts[TSHEG.join(seg[i : i + n])] in found:
                        in_word += n
                        words.append(ewts[TSHEG.join(seg[i : i + n])])
                        i += n
                        break
                else:
                    i += 1
        reasons = {}
        for seg in segs:
            for s in seg:
                r = why(ewts[s])
                reasons[r] = reasons.get(r, 0) + 1
        missed = sorted({ewts[s] for seg in segs for s in seg if why(ewts[s]) == "miss"})
        per_text[path.rsplit("/", 1)[-1]] = {
            "syllables": total,
            "syllable_has_entry": round(single / total, 4),
            "syllable_tokens_by_outcome": {k: round(v / total, 4) for k, v in reasons.items()},
            "syllables_inside_multisyllable_headword": round(in_word / total, 4),
            "distinct_multisyllable_words": len(set(words)),
            "missed_syllables_sample": missed[:40],
        }
    report["texts"] = per_text

    # 2. Word list (botok uncompound_lexicon forms).
    forms = []
    for line in open(wordlist, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        forms.append(line.split("\t")[0].strip(TSHEG))
    wkeys = reverse(cli, forms)
    wfound = check(wkeys)
    report["wordlist"] = {
        "forms": len(forms),
        "has_entry": round(sum(k in wfound for k in wkeys) / len(forms), 4),
        "missed_sample": [k for k in wkeys if k not in wfound][:40],
    }

    # 3. Latency and shape of full lookups, on terms known to exist.
    hits = sorted(found)
    rng.shuffle(hits)
    times, sizes, ndicts, markup = [], [], [], {}
    dicts_seen = {}
    for k in hits[:40]:
        body, t, size = call("/term/bo/" + urllib.parse.quote(k))
        times.append(t)
        sizes.append(size)
        ndicts.append(len(body))
        for name, text in body.items():
            dicts_seen[name] = dicts_seen.get(name, 0) + 1
            for label, pat in [
                ("wylie_braces", r"\{[^}]+\}"),
                ("angle_tags", r"<[a-z]+>"),
                ("sound", r"\[sound:"),
                ("literal_backslash_n", r"\\n"),
                ("separator", r"\n-----\n"),
            ]:
                if re.search(pat, text):
                    markup[label] = markup.get(label, 0) + 1
        time.sleep(PAUSE / 2)
    ptimes = []
    for k in hits[40:60]:
        prefix = k.split(" ")[0]
        _, t, _ = call("/terms/bo/" + urllib.parse.quote(prefix) + "?maxResults=10")
        ptimes.append(t)
        time.sleep(PAUSE / 2)
    report["lookup"] = {
        "requests": len(times),
        "median_s": round(statistics.median(times), 3),
        "max_s": round(max(times), 3),
        "median_bytes": int(statistics.median(sizes)),
        "max_bytes": max(sizes),
        "median_dictionaries_per_entry": statistics.median(ndicts),
        "max_dictionaries_per_entry": max(ndicts),
        "markup_in_definitions": markup,
        "dictionaries_seen": dict(sorted(dicts_seen.items(), key=lambda x: -x[1])),
        "prefix_median_s": round(statistics.median(ptimes), 3),
    }
    json.dump(report, sys.stdout, ensure_ascii=False, indent=1)


if __name__ == "__main__":
    main()
