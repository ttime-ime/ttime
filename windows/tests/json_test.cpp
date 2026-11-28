// Tests windows/common/Json against what the core actually returns through the C
// interface, plus escapes, key order and malformed input. Standard C++ only, so it
// runs wherever the FFI smoke runs (scripts/build-ffi-smoke.sh).

#include "Json.h"
#include "ttime.h"

#include <cstdio>
#include <string>

using ttime_json::Parse;
using ttime_json::Value;

static int failures = 0;

static void Check(bool ok, const char *label) {
    if (!ok) {
        failures++;
        std::fprintf(stderr, "FAIL %s\n", label);
    }
}

static Value ParseOwned(char *json, const char *label) {
    Value v;
    Check(json != nullptr, label);
    Check(Parse(json, &v), label);
    ttime_string_free(json);
    return v;
}

static ttime_outcome Key(ttime_composer *c, const char *text) {
    return ttime_composer_handle(c, TTIME_KEY_TEXT, text, false);
}

int main() {
    // Plain JSON: nesting, escapes, numbers, order.
    {
        Value v;
        Check(Parse(R"({"b":[1,2,{"x":null}],"a":"q\"\\\n\u0f40\ud83d\ude00","n":-2.5e1,"t":true})",
                    &v),
              "parse mixed document");
        Check(v.String("a") == "q\"\\\n\xE0\xBD\x80\xF0\x9F\x98\x80", "escapes and surrogate pair");
        Check(v.Array("b").size() == 3 && v.Array("b")[2].IsNull("x"), "nested array and null");
        Check(v.Get("n") && v.Get("n")->AsNumber() == -25.0, "number");
        Check(v.Bool("t") && !v.Bool("missing"), "bool and default");
        Check(v.String("missing", "d") == "d" && v.Int("a", 7) == 7, "wrong type gives default");
        Value inner;
        Check(Parse(R"({"selected":3,"words":["x"]})", &inner) && inner.Int("selected") == 3,
              "key order does not matter");
    }
    {
        const char *bad[] = {"",
                             "{",
                             "{\"a\":}",
                             "[1,]",
                             "\"unterminated",
                             "{\"a\":1} x",
                             "\"\\ud800\"",
                             "\"raw\ncontrol\"",
                             "nul"};
        for (const char *b : bad) {
            Value v;
            Check(!Parse(b, &v) && v.IsNull(), b);
        }
        Value v;
        Check(!Parse(nullptr, &v), "null input");
    }
    // A key inside a nested object must not be taken for a top-level one.
    {
        Value v;
        Check(Parse(R"({"results":[{"category":"marks"}],"category":null})", &v), "symbols-like");
        Check(v.IsNull("category"), "top-level category, not the result's");
    }

    // Suggestions and accents from a real composer.
    {
        const char tsv[] = "prajñā\t100\tb\nprajña\t10\t-\n";
        ttime_lexicon *lex =
            ttime_lexicon_new(reinterpret_cast<const uint8_t *>(tsv), sizeof(tsv) - 1);
        ttime_composer *c = ttime_composer_new(false);
        ttime_composer_set_lexicon(c, lex);
        ttime_composer_set_accents(c, true);
        ttime_outcome o = ttime_composer_set_latin(c, true);
        ttime_outcome_free(&o);
        for (const char *k : {"P", "r", "a"}) {
            o = Key(c, k);
            ttime_outcome_free(&o);
        }
        Value s = ParseOwned(ttime_composer_suggestion_json(c), "suggestion json");
        Check(s.Strings("words").size() == 2 && s.Strings("words")[0] == "Prajñā",
              "suggested words");
        Check(s.Int("selected", -1) == 0 && s.String("buffer") == "Pra", "selected and buffer");

        o = ttime_composer_handle(c, TTIME_KEY_TEXT, "a", true);  // hold "a"
        ttime_outcome_free(&o);
        Value a = ParseOwned(ttime_composer_accent_json(c), "accent json");
        Check(a.Strings("options").size() == 1 && a.Strings("options")[0] == "ā", "accent options");
        Check(a.IsNull("selected"), "nothing highlighted is null");
        ttime_composer_free(c);
        ttime_lexicon_free(lex);
    }

    // Stacker: alphabet and state.
    {
        Value alpha = ParseOwned(ttime_stack_alphabet_json(), "alphabet json");
        Check(alpha.Array("consonants").size() >= 30, "consonants");
        Check(!alpha.Array("consonants")[0].String("key").empty(), "letter key");
        Check(!alpha.Array("vowels").empty() && !alpha.Array("marks").empty(), "vowels and marks");

        ttime_stacker *s = ttime_stacker_new(false);
        ttime_stacker_use_preset(s, "r g y");
        ttime_stacker_type(s, "k");
        Value st = ParseOwned(ttime_stacker_state_json(s), "stacker state json");
        Check(st.Strings("layers").size() == 3 && st.Strings("layers")[0] == "r", "layers");
        Check(st.String("typed") == "k" && st.String("typedKey") == "k", "typed and typedKey");
        const Value *r = st.Get("result");
        Check(r && r->String("kind") == "built" && r->String("shortest") == "rgya", "built result");
        ttime_stacker_use_preset(s, "W k");
        Value bad = ParseOwned(ttime_stacker_state_json(s), "stacker failed json");
        Check(bad.Get("result") && bad.Get("result")->String("kind") == "failed" &&
                  !bad.Get("result")->String("error").empty(),
              "failed result");
        ttime_stacker_free(s);
    }

    // Symbols state.
    {
        ttime_symbols_model *m = ttime_symbols_model_new();
        Value st = ParseOwned(ttime_symbols_model_state_json(m), "symbols state json");
        Check(st.Strings("categories").size() >= 5, "categories");
        Check(st.Array("results").size() >= 50, "results");
        Check(st.IsNull("category"), "all categories");
        bool paluta = false, anusvara = false;
        for (const Value &e : st.Array("results")) {
            if (e.String("id") == "paluta") paluta = e.String("display") == e.String("text");
            if (e.String("id") == "anusvara") anusvara = e.String("display") != e.String("text");
        }
        Check(paluta && anusvara, "display with and without a dotted circle");
        ttime_symbols_model_free(m);
    }

    std::printf(failures == 0 ? "json_test: all passed\n" : "json_test: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
