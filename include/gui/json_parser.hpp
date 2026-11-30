#pragma once

#include <cctype>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;

    JsonValue() : _data(nullptr) {}
    JsonValue(std::nullptr_t) : _data(nullptr) {}
    JsonValue(bool b) : _data(b) {}
    JsonValue(double d) : _data(d) {}
    JsonValue(std::string s) : _data(std::move(s)) {}
    JsonValue(Array a) : _data(std::move(a)) {}
    JsonValue(Object o) : _data(std::move(o)) {}

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(_data); }
    bool isBool() const { return std::holds_alternative<bool>(_data); }
    bool isNumber() const { return std::holds_alternative<double>(_data); }
    bool isString() const { return std::holds_alternative<std::string>(_data); }
    bool isArray() const { return std::holds_alternative<Array>(_data); }
    bool isObject() const { return std::holds_alternative<Object>(_data); }

    bool contains(const std::string& key) const {
        if (!isObject()) return false;
        return std::get<Object>(_data).count(key) > 0;
    }

    const JsonValue& operator[](const std::string& key) const {
        static const JsonValue nullVal;
        if (!isObject()) return nullVal;
        const auto& obj = std::get<Object>(_data);
        auto it = obj.find(key);
        return (it != obj.end()) ? it->second : nullVal;
    }

    const JsonValue& operator[](std::size_t index) const {
        static const JsonValue nullVal;
        if (!isArray()) return nullVal;
        const auto& arr = std::get<Array>(_data);
        return (index < arr.size()) ? arr[index] : nullVal;
    }

    const Array& asArray() const {
        static const Array empty;
        return isArray() ? std::get<Array>(_data) : empty;
    }

    const Object& asObject() const {
        static const Object empty;
        return isObject() ? std::get<Object>(_data) : empty;
    }

    std::string asString(const std::string& def = "") const {
        return isString() ? std::get<std::string>(_data) : def;
    }

    int asInt(int def = 0) const {
        return isNumber() ? static_cast<int>(std::get<double>(_data)) : def;
    }

    float asFloat(float def = 0.0f) const {
        return isNumber() ? static_cast<float>(std::get<double>(_data)) : def;
    }

    bool asBool(bool def = false) const {
        return isBool() ? std::get<bool>(_data) : def;
    }

    static JsonValue parse(const std::string& src) {
        Parser p(src);
        return p.parseRoot();
    }

    static JsonValue parseFile(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot open JSON file: " + path);
        }
        std::ostringstream ss;
        ss << file.rdbuf();
        return parse(ss.str());
    }

private:
    Storage _data;

    class Parser {
    public:
        explicit Parser(const std::string& src) : _src(src) {}

        JsonValue parseRoot() {
            skipWs();
            JsonValue val = parseValue();
            skipWs();
            return val;
        }

    private:
        const std::string& _src;
        std::size_t _pos{0};

        void skipWs() {
            while (_pos < _src.size() && std::isspace(static_cast<unsigned char>(_src[_pos]))) {
                ++_pos;
            }
        }

        char peek() const {
            if (_pos >= _src.size()) throw std::runtime_error("Unexpected end of JSON");
            return _src[_pos];
        }

        char consume() {
            char c = peek();
            ++_pos;
            return c;
        }

        JsonValue parseValue() {
            skipWs();
            char c = peek();
            if (c == '{') return parseObject();
            if (c == '[') return parseArray();
            if (c == '"') return parseString();
            if (c == 't') { expectLiteral("true"); return true; }
            if (c == 'f') { expectLiteral("false"); return false; }
            if (c == 'n') { expectLiteral("null"); return nullptr; }
            if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
            throw std::runtime_error("Invalid JSON token");
        }

        void expectLiteral(const std::string& lit) {
            for (char expected : lit) {
                if (consume() != expected) throw std::runtime_error("Invalid JSON literal");
            }
        }

        std::string parseString() {
            if (consume() != '"') throw std::runtime_error("Expected '\"'");
            std::string out;
            while (_pos < _src.size()) {
                char c = consume();
                if (c == '"') return out;
                if (c == '\\') {
                    char esc = consume();
                    switch (esc) {
                        case '"':  out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/':  out += '/'; break;
                        case 'b':  out += '\b'; break;
                        case 'f':  out += '\f'; break;
                        case 'n':  out += '\n'; break;
                        case 'r':  out += '\r'; break;
                        case 't':  out += '\t'; break;
                        default:   out += esc; break;
                    }
                } else {
                    out += c;
                }
            }
            throw std::runtime_error("Unterminated string in JSON");
        }

        double parseNumber() {
            std::size_t start = _pos;
            if (_src[_pos] == '-') ++_pos;
            while (_pos < _src.size() && std::isdigit(static_cast<unsigned char>(_src[_pos]))) ++_pos;
            if (_pos < _src.size() && _src[_pos] == '.') {
                ++_pos;
                while (_pos < _src.size() && std::isdigit(static_cast<unsigned char>(_src[_pos]))) ++_pos;
            }
            if (_pos < _src.size() && (_src[_pos] == 'e' || _src[_pos] == 'E')) {
                ++_pos;
                if (_pos < _src.size() && (_src[_pos] == '+' || _src[_pos] == '-')) ++_pos;
                while (_pos < _src.size() && std::isdigit(static_cast<unsigned char>(_src[_pos]))) ++_pos;
            }
            return std::stod(_src.substr(start, _pos - start));
        }

        Array parseArray() {
            consume(); // '['
            Array arr;
            skipWs();
            if (peek() == ']') {
                consume();
                return arr;
            }
            while (true) {
                arr.push_back(parseValue());
                skipWs();
                char c = consume();
                if (c == ']') break;
                if (c != ',') throw std::runtime_error("Expected ',' or ']' in array");
            }
            return arr;
        }

        Object parseObject() {
            consume(); // '{'
            Object obj;
            skipWs();
            if (peek() == '}') {
                consume();
                return obj;
            }
            while (true) {
                skipWs();
                std::string key = parseString();
                skipWs();
                if (consume() != ':') throw std::runtime_error("Expected ':' in object");
                obj[key] = parseValue();
                skipWs();
                char c = consume();
                if (c == '}') break;
                if (c != ',') throw std::runtime_error("Expected ',' or '}' in object");
            }
            return obj;
        }
    };
};