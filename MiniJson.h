#ifndef MINI_JSON_H
#define MINI_JSON_H

#include <cctype>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct JsonValue
{
    enum Type { Null, Bool, Number, String, Array, Object };

    Type type = Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::map<std::string, JsonValue> objVal;

    bool isNull() const { return type == Null; }
    bool isBool() const { return type == Bool; }
    bool isNumber() const { return type == Number; }
    bool isString() const { return type == String; }
    bool isArray() const { return type == Array; }
    bool isObject() const { return type == Object; }

    bool has(const std::string& key) const
    {
        return type == Object && objVal.find(key) != objVal.end();
    }

    const JsonValue& get(const std::string& key) const
    {
        static const JsonValue nullVal;
        if (type != Object) return nullVal;
        auto it = objVal.find(key);
        return (it != objVal.end()) ? it->second : nullVal;
    }

    const JsonValue& at(size_t i) const
    {
        static const JsonValue nullVal;
        if (type != Array || i >= arrVal.size()) return nullVal;
        return arrVal[i];
    }

    double asDouble(double def = 0.0) const { return (type == Number) ? numVal : def; }
    float asFloat(float def = 0.0f) const { return (type == Number) ? static_cast<float>(numVal) : def; }
    int asInt(int def = 0) const { return (type == Number) ? static_cast<int>(numVal) : def; }
    bool asBool(bool def = false) const { return (type == Bool) ? boolVal : def; }
    const std::string& asString() const { return strVal; }
    size_t size() const
    {
        if (type == Array) return arrVal.size();
        if (type == Object) return objVal.size();
        return 0;
    }
};

class MiniJsonParser
{
public:
    static bool parse(const std::string& src, JsonValue& out)
    {
        MiniJsonParser p(src);
        p.skipWs();
        if (!p.parseValue(out))
            return false;
        return true;
    }

private:
    const std::string& s;
    size_t pos = 0;

    explicit MiniJsonParser(const std::string& src) : s(src), pos(0) {}

    void skipWs()
    {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n'))
            ++pos;
    }

    bool parseValue(JsonValue& out)
    {
        skipWs();
        if (pos >= s.size()) return false;
        char c = s[pos];
        if (c == '{') return parseObject(out);
        if (c == '[') return parseArray(out);
        if (c == '"') return parseStringValue(out);
        if (c == 't' && s.compare(pos, 4, "true") == 0) { pos += 4; out.type = JsonValue::Bool; out.boolVal = true; return true; }
        if (c == 'f' && s.compare(pos, 5, "false") == 0) { pos += 5; out.type = JsonValue::Bool; out.boolVal = false; return true; }
        if (c == 'n' && s.compare(pos, 4, "null") == 0) { pos += 4; out.type = JsonValue::Null; return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber(out);
        return false;
    }

    bool parseStringRaw(std::string& out)
    {
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size())
        {
            char c = s[pos++];
            if (c == '"') return true;
            if (c == '\\')
            {
                if (pos >= s.size()) return false;
                char e = s[pos++];
                switch (e)
                {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u':
                    {
                        if (pos + 4 > s.size()) return false;
                        unsigned int code = 0;
                        for (int i = 0; i < 4; ++i)
                        {
                            char h = s[pos++];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= (h - '0');
                            else if (h >= 'a' && h <= 'f') code |= (h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= (h - 'A' + 10);
                        }
                        if (code < 0x80) out.push_back(static_cast<char>(code));
                        else out.push_back('?');
                        break;
                    }
                    default: out.push_back(e); break;
                }
            }
            else
            {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseStringValue(JsonValue& out)
    {
        out.type = JsonValue::String;
        return parseStringRaw(out.strVal);
    }

    bool parseNumber(JsonValue& out)
    {
        size_t start = pos;
        if (s[pos] == '-') ++pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        if (pos < s.size() && s[pos] == '.')
        {
            ++pos;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        }
        if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E'))
        {
            ++pos;
            if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        }
        out.type = JsonValue::Number;
        out.numVal = std::strtod(s.c_str() + start, nullptr);
        return pos > start;
    }

    bool parseArray(JsonValue& out)
    {
        ++pos; // '['
        out.type = JsonValue::Array;
        out.arrVal.clear();
        skipWs();
        if (pos < s.size() && s[pos] == ']') { ++pos; return true; }
        while (pos < s.size())
        {
            JsonValue elem;
            if (!parseValue(elem)) return false;
            out.arrVal.push_back(std::move(elem));
            skipWs();
            if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
            if (pos < s.size() && s[pos] == ']') { ++pos; return true; }
            return false;
        }
        return false;
    }

    bool parseObject(JsonValue& out)
    {
        ++pos; // '{'
        out.type = JsonValue::Object;
        out.objVal.clear();
        skipWs();
        if (pos < s.size() && s[pos] == '}') { ++pos; return true; }
        while (pos < s.size())
        {
            skipWs();
            std::string key;
            if (!parseStringRaw(key)) return false;
            skipWs();
            if (pos >= s.size() || s[pos] != ':') return false;
            ++pos;
            JsonValue val;
            if (!parseValue(val)) return false;
            out.objVal[std::move(key)] = std::move(val);
            skipWs();
            if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
            if (pos < s.size() && s[pos] == '}') { ++pos; return true; }
            return false;
        }
        return false;
    }
};

#endif
