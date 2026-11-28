#include "Json.h"

#include <cstdlib>
#include <cstring>

namespace ttime_json {

namespace {
const std::string kEmptyString;
const std::vector<Value> kEmptyArray;
constexpr int kMaxDepth = 64;

void AppendUtf8(std::string *out, unsigned cp) {
    if (cp < 0x80) {
        out->push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
}  // namespace

class Parser {
public:
    explicit Parser(const char *p) : p_(p) {}

    bool Document(Value *out) {
        Space();
        if (!ParseValue(out, 0)) return false;
        Space();
        return *p_ == '\0';  // nothing after the value
    }

private:
    const char *p_;

    void Space() {
        while (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r') p_++;
    }

    bool Literal(const char *word) {
        size_t n = std::strlen(word);
        if (std::strncmp(p_, word, n) != 0) return false;
        p_ += n;
        return true;
    }

    bool Hex4(unsigned *out) {
        unsigned v = 0;
        for (int i = 0; i < 4; i++) {
            int d = HexDigit(p_[i]);
            if (d < 0) return false;
            v = v * 16 + static_cast<unsigned>(d);
        }
        p_ += 4;
        *out = v;
        return true;
    }

    bool ParseString(std::string *out) {
        if (*p_ != '"') return false;
        p_++;
        out->clear();
        while (*p_ != '"') {
            const unsigned char c = static_cast<unsigned char>(*p_);
            if (c == '\0' || c < 0x20) return false;  // unterminated, or a raw control char
            if (c != '\\') {
                out->push_back(*p_++);
                continue;
            }
            p_++;
            switch (*p_++) {
            case '"':
                out->push_back('"');
                break;
            case '\\':
                out->push_back('\\');
                break;
            case '/':
                out->push_back('/');
                break;
            case 'b':
                out->push_back('\b');
                break;
            case 'f':
                out->push_back('\f');
                break;
            case 'n':
                out->push_back('\n');
                break;
            case 'r':
                out->push_back('\r');
                break;
            case 't':
                out->push_back('\t');
                break;
            case 'u': {
                unsigned cp = 0;
                if (!Hex4(&cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {  // high surrogate: needs its pair
                    unsigned lo = 0;
                    if (p_[0] != '\\' || p_[1] != 'u') return false;
                    p_ += 2;
                    if (!Hex4(&lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return false;  // a lone low surrogate
                }
                AppendUtf8(out, cp);
                break;
            }
            default:
                return false;
            }
        }
        p_++;
        return true;
    }

    bool ParseNumber(Value *out) {
        const char *start = p_;
        if (*p_ == '-') p_++;
        if (!(*p_ >= '0' && *p_ <= '9')) return false;
        while ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || *p_ == '+' ||
               *p_ == '-') {
            p_++;
        }
        char *end = nullptr;
        double v = std::strtod(start, &end);
        if (end != p_) return false;
        out->type_ = Value::Type::Number;
        out->number_ = v;
        return true;
    }

    bool ParseValue(Value *out, int depth) {
        if (depth > kMaxDepth) return false;
        *out = Value();
        switch (*p_) {
        case 'n':
            return Literal("null");
        case 't':
            if (!Literal("true")) return false;
            out->type_ = Value::Type::Bool;
            out->bool_ = true;
            return true;
        case 'f':
            if (!Literal("false")) return false;
            out->type_ = Value::Type::Bool;
            return true;
        case '"':
            out->type_ = Value::Type::String;
            return ParseString(&out->string_);
        case '[': {
            p_++;
            out->type_ = Value::Type::Array;
            Space();
            if (*p_ == ']') {
                p_++;
                return true;
            }
            while (true) {
                Space();
                out->array_.emplace_back();
                if (!ParseValue(&out->array_.back(), depth + 1)) return false;
                Space();
                if (*p_ == ',') {
                    p_++;
                    continue;
                }
                if (*p_ == ']') {
                    p_++;
                    return true;
                }
                return false;
            }
        }
        case '{': {
            p_++;
            out->type_ = Value::Type::Object;
            Space();
            if (*p_ == '}') {
                p_++;
                return true;
            }
            while (true) {
                Space();
                std::string key;
                if (!ParseString(&key)) return false;
                Space();
                if (*p_++ != ':') return false;
                Space();
                out->object_.emplace_back(std::move(key), Value());
                if (!ParseValue(&out->object_.back().second, depth + 1)) return false;
                Space();
                if (*p_ == ',') {
                    p_++;
                    continue;
                }
                if (*p_ == '}') {
                    p_++;
                    return true;
                }
                return false;
            }
        }
        default:
            return ParseNumber(out);
        }
    }
};

const std::string &Value::AsString() const {
    return type_ == Type::String ? string_ : kEmptyString;
}

const std::vector<Value> &Value::AsArray() const {
    return type_ == Type::Array ? array_ : kEmptyArray;
}

const Value *Value::Get(const char *key) const {
    if (type_ != Type::Object || !key) return nullptr;
    for (const auto &member : object_) {
        if (member.first == key) return &member.second;
    }
    return nullptr;
}

std::string Value::String(const char *key, const std::string &def) const {
    const Value *v = Get(key);
    return v && v->type_ == Type::String ? v->string_ : def;
}

int Value::Int(const char *key, int def) const {
    const Value *v = Get(key);
    return v ? v->AsInt(def) : def;
}

bool Value::Bool(const char *key, bool def) const {
    const Value *v = Get(key);
    return v ? v->AsBool(def) : def;
}

bool Value::IsNull(const char *key) const {
    const Value *v = Get(key);
    return !v || v->IsNull();
}

const std::vector<Value> &Value::Array(const char *key) const {
    const Value *v = Get(key);
    return v ? v->AsArray() : kEmptyArray;
}

std::vector<std::string> Value::Strings(const char *key) const {
    std::vector<std::string> out;
    for (const Value &v : Array(key)) {
        if (v.type_ == Type::String) out.push_back(v.string_);
    }
    return out;
}

bool Parse(const char *text, Value *out) {
    if (!out) return false;
    *out = Value();
    if (!text) return false;
    Parser parser(text);
    Value v;
    if (!parser.Document(&v)) return false;
    *out = std::move(v);
    return true;
}

}  // namespace ttime_json
