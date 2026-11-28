#pragma once

// A small, complete JSON reader for the state the core returns through the C
// interface (ttime_*_json). It parses the whole document, so fields are found by
// name at their own level, in any order, and escapes (\" \\ \n \uXXXX, surrogate
// pairs) are decoded. Standard C++ only: no Windows headers, so it is testable
// anywhere. Strings stay UTF-8; the caller converts.

#include <string>
#include <utility>
#include <vector>

namespace ttime_json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type() const { return type_; }
    bool IsNull() const { return type_ == Type::Null; }

    // This value as each type; the default when it is another type.
    bool AsBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    double AsNumber(double def = 0) const { return type_ == Type::Number ? number_ : def; }
    int AsInt(int def = 0) const { return type_ == Type::Number ? static_cast<int>(number_) : def; }
    const std::string &AsString() const;        // "" unless a string
    const std::vector<Value> &AsArray() const;  // empty unless an array

    // An object's member, or nullptr when this is not an object or has no such key.
    const Value *Get(const char *key) const;

    // Shorthands for a member of this object.
    std::string String(const char *key, const std::string &def = std::string()) const;
    int Int(const char *key, int def = 0) const;
    bool Bool(const char *key, bool def = false) const;
    // Null when the member is missing or null.
    bool IsNull(const char *key) const;
    const std::vector<Value> &Array(const char *key) const;
    // The strings of an array member (non-strings are skipped).
    std::vector<std::string> Strings(const char *key) const;

private:
    friend class Parser;
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<Value> array_;
    std::vector<std::pair<std::string, Value>> object_;
};

// Parses `text` (UTF-8). False, with `out` left null, for malformed input.
bool Parse(const char *text, Value *out);

}  // namespace ttime_json
