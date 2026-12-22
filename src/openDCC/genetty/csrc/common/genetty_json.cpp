/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * MemFabric_Hybrid is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *          http://license.coscl.org.cn/MulanPSL2
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 */
#include "genetty_json.h"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace ock {
namespace openDCC {

/*
 * Deserializer of the json text, a recursive descent parser which fills the node in place and reports all the
 * errors through error_.
 */
class JsonNode::Deserializer {
public:
    explicit Deserializer(const std::string &text) noexcept : text_(text) {}

    bool Deserialize(JsonNode &node)
    {
        /* an empty text is accepted as a null node */
        if (text_.empty()) {
            node.Reset();
            return true;
        }

        /* step1: skip the leading whitespace and parse the root value */
        SkipWhitespace();
        if (!ParseValue(node, 0)) {
            return false;
        }

        /* step2: only whitespace is allowed after the root value */
        SkipWhitespace();
        if (currentPos_ != text_.size()) {
            lastError_ = "unexpected trailing characters";
            return false;
        }

        return true;
    }

    const std::string &LastError() const noexcept
    {
        return lastError_;
    }

private:
    /* the nesting depth is limited to avoid a stack overflow on a deeply nested input */
    static constexpr uint32_t MAX_DEPTH = 256;

    bool ParseValue(JsonNode &node, uint32_t depth)
    {
        if (depth > MAX_DEPTH) {
            lastError_ = "exceeds the max depth";
            return false;
        }

        SkipWhitespace();
        if (currentPos_ >= text_.size()) {
            lastError_ = "unexpected end of input";
            return false;
        }

        /* dispatch the value by the first non-space character */
        switch (text_[currentPos_]) {
            case 'n':
                return ParseNull(node);
            case 't':
                return ParseBoolean(node, true);
            case 'f':
                return ParseBoolean(node, false);
            case '"':
                return ParseStringValue(node);
            case '[':
                return ParseArray(node, depth);
            case '{':
                return ParseObject(node, depth);
            default:
                return ParseNumber(node);
        }
    }

    bool ParseNull(JsonNode &node)
    {
        /* match the literal, nothing is consumed when it does not match */
        if (!Match("null")) {
            lastError_ = "invalid null literal";
            return false;
        }

        node.Reset();
        node.type_ = NODE_TYPE_NULL;
        return true;
    }

    bool ParseBoolean(JsonNode &node, bool value)
    {
        /* match the literal, nothing is consumed when it does not match */
        if (!Match(value ? "true" : "false")) {
            lastError_ = "invalid boolean literal";
            return false;
        }

        node.Reset();
        node.type_ = NODE_TYPE_BOOLEAN;
        node.value_.booleanValue = value;
        return true;
    }

    bool ParseStringValue(JsonNode &node)
    {
        /* parse the string text first, then allocate the node value */
        std::string value;
        if (!ParseString(value)) {
            return false;
        }

        auto *text = new std::string(value);
        node.Reset();
        node.type_ = NODE_TYPE_STRING;
        node.value_.stringValue = text;
        return true;
    }

    bool ScanNumber(std::string &token, bool &isInteger)
    {
        /* step1: optional sign */
        size_t start = currentPos_;
        if (currentPos_ < text_.size() && (text_[currentPos_] == '-' || text_[currentPos_] == '+')) {
            ++currentPos_;
        }

        /* step2: integer part, at least one digit is required */
        bool hasInteger = false;
        while (currentPos_ < text_.size() && IsDigit(text_[currentPos_])) {
            ++currentPos_;
            hasInteger = true;
        }
        if (!hasInteger) {
            lastError_ = "invalid number";
            return false;
        }

        /* step3: optional fraction */
        isInteger = true;
        if (currentPos_ < text_.size() && text_[currentPos_] == '.') {
            isInteger = false;
            ++currentPos_;
            while (currentPos_ < text_.size() && IsDigit(text_[currentPos_])) {
                ++currentPos_;
            }
        }

        /* step4: optional exponent */
        if (currentPos_ < text_.size() && (text_[currentPos_] == 'e' || text_[currentPos_] == 'E')) {
            isInteger = false;
            ++currentPos_;
            if (currentPos_ < text_.size() && (text_[currentPos_] == '+' || text_[currentPos_] == '-')) {
                ++currentPos_;
            }
            while (currentPos_ < text_.size() && IsDigit(text_[currentPos_])) {
                ++currentPos_;
            }
        }

        token = text_.substr(start, currentPos_ - start);
        return true;
    }

    bool ParseNumber(JsonNode &node)
    {
        std::string token;
        bool isInteger = false;
        if (!ScanNumber(token, isInteger)) {
            return false;
        }

        /* step1: an integer token is stored as int64 when it fits */
        char *end = nullptr;
        if (isInteger) {
            errno = 0;
            long long value = std::strtoll(token.c_str(), &end, 10);
            if (errno == 0 && end == token.c_str() + token.size()) {
                node.Reset();
                node.type_ = NODE_TYPE_INT64;
                node.value_.int64Value = static_cast<int64_t>(value);
                return true;
            }
        }

        /* step2: fall back to double for a fraction, an exponent or an int64 overflow */
        errno = 0;
        double doubleValue = std::strtod(token.c_str(), &end);
        if (end != token.c_str() + token.size()) {
            lastError_ = "invalid number";
            return false;
        }

        node.Reset();
        node.type_ = NODE_TYPE_DOUBLE;
        node.value_.doubleValue = doubleValue;
        return true;
    }

    bool ParseArray(JsonNode &node, uint32_t depth)
    {
        /* step1: consume '[' and handle the empty array */
        ++currentPos_;
        std::vector<std::unique_ptr<JsonNode>> items;
        SkipWhitespace();
        if (currentPos_ < text_.size() && text_[currentPos_] == ']') {
            ++currentPos_;
            return AssignArray(node, items);
        }

        /* step2: parse the elements into temporary nodes, the final vector is built after the size is known */
        while (true) {
            auto item = std::unique_ptr<JsonNode>(new (std::nothrow) JsonNode());
            if (item == nullptr) {
                lastError_ = "out of memory";
                return false;
            }

            if (!ParseValue(*item, depth + 1)) {
                return false;
            }
            items.push_back(std::move(item));

            /* step3: consume ',' or finish the array */
            SkipWhitespace();
            if (currentPos_ >= text_.size()) {
                lastError_ = "unexpected end of array";
                return false;
            }
            if (text_[currentPos_] == ',') {
                ++currentPos_;
                continue;
            }
            if (text_[currentPos_] == ']') {
                ++currentPos_;
                break;
            }

            lastError_ = "expected ',' or ']'";
            return false;
        }

        return AssignArray(node, items);
    }

    bool AssignArray(JsonNode &node, const std::vector<std::unique_ptr<JsonNode>> &items)
    {
        /* step1: build the vector with the final size */
        auto array = std::unique_ptr<std::vector<JsonNode>>(new (std::nothrow) std::vector<JsonNode>(items.size()));
        if (array == nullptr) {
            lastError_ = "out of memory";
            return false;
        }

        /* step2: move the content of the temporary nodes into the vector elements */
        for (size_t i = 0; i < items.size(); ++i) {
            JsonNode &child = (*array)[i];
            child.type_ = items[i]->type_;
            child.value_ = items[i]->value_;
            items[i]->type_ = NODE_TYPE_NULL;
            items[i]->value_ = JsonNodeValue{};
        }

        /* step3: attach the vector to the node */
        node.Reset();
        node.type_ = NODE_TYPE_ARRAY;
        node.value_.arrayValue = array.release();
        return true;
    }

    bool ParseObjectEntry(std::map<std::string, JsonNode> &object, uint32_t depth)
    {
        /* step1: parse the key */
        SkipWhitespace();
        if (currentPos_ >= text_.size() || text_[currentPos_] != '"') {
            lastError_ = "expected object key";
            return false;
        }

        std::string key;
        if (!ParseString(key)) {
            return false;
        }

        /* step2: expect ':' after the key */
        SkipWhitespace();
        if (currentPos_ >= text_.size() || text_[currentPos_] != ':') {
            lastError_ = "expected ':'";
            return false;
        }
        ++currentPos_;

        /* step3: parse the value into the child, a duplicate key overwrites the previous value */
        auto result = object.try_emplace(key);
        return ParseValue(result.first->second, depth + 1);
    }

    bool ParseObject(JsonNode &node, uint32_t depth)
    {
        /* step1: consume '{' and handle the empty object */
        ++currentPos_;
        auto object =
            std::unique_ptr<std::map<std::string, JsonNode>>(new (std::nothrow) std::map<std::string, JsonNode>());
        if (object == nullptr) {
            lastError_ = "out of memory";
            return false;
        }

        SkipWhitespace();
        if (currentPos_ < text_.size() && text_[currentPos_] == '}') {
            ++currentPos_;
            return AssignObject(node, object);
        }

        /* step2: parse the entries and the separators */
        while (true) {
            if (!ParseObjectEntry(*object, depth)) {
                return false;
            }

            SkipWhitespace();
            if (currentPos_ >= text_.size()) {
                lastError_ = "unexpected end of object";
                return false;
            }
            if (text_[currentPos_] == ',') {
                ++currentPos_;
                continue;
            }
            if (text_[currentPos_] == '}') {
                ++currentPos_;
                break;
            }

            lastError_ = "expected ',' or '}'";
            return false;
        }

        return AssignObject(node, object);
    }

    bool AssignObject(JsonNode &node, std::unique_ptr<std::map<std::string, JsonNode>> &object)
    {
        /* attach the map to the node */
        node.Reset();
        node.type_ = NODE_TYPE_OBJECT;
        node.value_.mapValue = object.release();
        return true;
    }

    bool ParseString(std::string &out)
    {
        if (currentPos_ >= text_.size() || text_[currentPos_] != '"') {
            lastError_ = "expected string";
            return false;
        }
        ++currentPos_;

        while (currentPos_ < text_.size()) {
            char ch = text_[currentPos_];
            if (ch == '"') {
                ++currentPos_;
                return true;
            }
            if (static_cast<unsigned char>(ch) < 0x20) {
                lastError_ = "control character in string";
                return false;
            }
            if (ch != '\\') {
                out.push_back(ch);
                ++currentPos_;
                continue;
            }

            if (!ParseEscape(out)) {
                return false;
            }
        }

        lastError_ = "unterminated string";
        return false;
    }

    bool ParseEscape(std::string &out)
    {
        ++currentPos_;
        if (currentPos_ >= text_.size()) {
            lastError_ = "unfinished escape";
            return false;
        }

        char escape = text_[currentPos_++];
        switch (escape) {
            case '"':
                out.push_back('"');
                return true;
            case '\\':
                out.push_back('\\');
                return true;
            case '/':
                out.push_back('/');
                return true;
            case 'b':
                out.push_back('\b');
                return true;
            case 'f':
                out.push_back('\f');
                return true;
            case 'n':
                out.push_back('\n');
                return true;
            case 'r':
                out.push_back('\r');
                return true;
            case 't':
                out.push_back('\t');
                return true;
            case 'u': {
                uint32_t codePoint = 0;
                return ParseHex4(codePoint) && AppendUnicode(out, codePoint);
            }
            default:
                lastError_ = "invalid escape";
                return false;
        }
    }

    bool ParseHex4(uint32_t &value)
    {
        value = 0;
        for (uint32_t i = 0; i < 4; ++i) {
            if (currentPos_ >= text_.size()) {
                lastError_ = "unfinished unicode escape";
                return false;
            }

            char ch = text_[currentPos_++];
            uint32_t digit = 0;
            if (ch >= '0' && ch <= '9') {
                digit = static_cast<uint32_t>(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                digit = static_cast<uint32_t>(ch - 'a' + 10);
            } else if (ch >= 'A' && ch <= 'F') {
                digit = static_cast<uint32_t>(ch - 'A' + 10);
            } else {
                lastError_ = "invalid unicode escape";
                return false;
            }

            value = (value << 4) | digit;
        }

        return true;
    }

    bool AppendUnicode(std::string &out, uint32_t codePoint)
    {
        if (codePoint >= 0xD800 && codePoint <= 0xDBFF) {
            if (currentPos_ + 1 >= text_.size() || text_[currentPos_] != '\\' || text_[currentPos_ + 1] != 'u') {
                lastError_ = "missing low surrogate";
                return false;
            }

            currentPos_ += 2;
            uint32_t low = 0;
            if (!ParseHex4(low)) {
                return false;
            }
            if (low < 0xDC00 || low > 0xDFFF) {
                lastError_ = "invalid low surrogate";
                return false;
            }

            codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
        } else if (codePoint >= 0xDC00 && codePoint <= 0xDFFF) {
            lastError_ = "unexpected low surrogate";
            return false;
        }

        AppendUtf8(out, codePoint);
        return true;
    }

    static void AppendUtf8(std::string &out, uint32_t codePoint)
    {
        if (codePoint <= 0x7F) {
            out.push_back(static_cast<char>(codePoint));
        } else if (codePoint <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else if (codePoint <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        }
    }

    bool Match(const char *word) noexcept
    {
        size_t i = 0;
        while (word[i] != '\0') {
            if (currentPos_ + i >= text_.size() || text_[currentPos_ + i] != word[i]) {
                return false;
            }
            ++i;
        }

        currentPos_ += i;
        return true;
    }

    static bool IsDigit(char ch) noexcept
    {
        return ch >= '0' && ch <= '9';
    }

    void SkipWhitespace() noexcept
    {
        while (currentPos_ < text_.size()) {
            char ch = text_[currentPos_];
            if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
                break;
            }
            ++currentPos_;
        }
    }

private:
    const std::string &text_; /* ref to original string instead of copy */
    size_t currentPos_ = 0;   /* current position */
    std::string lastError_;   /* deserialize error message if failed */
};

std::string JsonNode::Deserialize(JsonNode &node, const std::string &text) noexcept
{
    try {
        Deserializer deserializer(text);
        if (!deserializer.Deserialize(node)) {
            node.Reset();
            return deserializer.LastError();
        }
        return {};
    } catch (...) {
        node.Reset();
        return "failed to parse json";
    }
}

class JsonNode::Serializer {
public:
    explicit Serializer(std::ostream &ostream) noexcept : ostream_(ostream) {}

    void Write(const JsonNode &node)
    {
        WriteValue(node);
    }

private:
    void WriteValue(const JsonNode &node)
    {
        switch (node.type_) {
            case NODE_TYPE_NULL:
                ostream_ << "null";
                break;
            case NODE_TYPE_BOOLEAN:
                ostream_ << (node.value_.booleanValue ? "true" : "false");
                break;
            case NODE_TYPE_INT64:
                WriteInt64(ostream_, node.value_.int64Value);
                break;
            case NODE_TYPE_DOUBLE:
                WriteDouble(ostream_, node.value_.doubleValue);
                break;
            case NODE_TYPE_STRING:
                if (node.value_.stringValue != nullptr) {
                    WriteString(ostream_, *node.value_.stringValue);
                } else {
                    ostream_ << "\"\"";
                }
                break;
            case NODE_TYPE_ARRAY:
                WriteArray(node);
                break;
            case NODE_TYPE_OBJECT:
                WriteObject(node);
                break;
            default:
                ostream_ << "null";
                break;
        }
    }

    void WriteArray(const JsonNode &node)
    {
        ostream_.put('[');
        if (node.value_.arrayValue != nullptr) {
            bool first = true;
            for (const auto &item : *node.value_.arrayValue) {
                if (!first) {
                    ostream_.put(',');
                }
                first = false;
                WriteValue(item);
            }
        }
        ostream_.put(']');
    }

    void WriteObject(const JsonNode &node)
    {
        ostream_.put('{');
        if (node.value_.mapValue != nullptr) {
            bool first = true;
            for (const auto &item : *node.value_.mapValue) {
                if (!first) {
                    ostream_.put(',');
                }
                first = false;
                WriteString(ostream_, item.first);
                ostream_.put(':');
                WriteValue(item.second);
            }
        }
        ostream_.put('}');
    }

    static void WriteInt64(std::ostream &ostream, int64_t value)
    {
        char buffer[32];
        auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        if (result.ec != std::errc()) {
            ostream.put('0');
            return;
        }

        ostream.write(buffer, static_cast<std::streamsize>(result.ptr - buffer));
    }

    static void WriteDouble(std::ostream &ostream, double value)
    {
        /* json has no inf and nan, report them as null as most of the json libraries do */
        if (!std::isfinite(value)) {
            ostream << "null";
            return;
        }

        char buffer[64];
        auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::general,
                                    std::numeric_limits<double>::max_digits10);
        if (result.ec != std::errc()) {
            ostream << "null";
            return;
        }

        ostream.write(buffer, static_cast<std::streamsize>(result.ptr - buffer));
    }

    static void WriteString(std::ostream &ostream, const std::string &value)
    {
        static const char HEX[] = "0123456789abcdef";

        ostream.put('"');
        for (char ch : value) {
            unsigned char byte = static_cast<unsigned char>(ch);
            if (byte == '"') {
                ostream << "\\\"";
            } else if (byte == '\\') {
                ostream << "\\\\";
            } else if (byte == '\b') {
                ostream << "\\b";
            } else if (byte == '\f') {
                ostream << "\\f";
            } else if (byte == '\n') {
                ostream << "\\n";
            } else if (byte == '\r') {
                ostream << "\\r";
            } else if (byte == '\t') {
                ostream << "\\t";
            } else if (byte < 0x20) {
                char escape[6] = {'\\', 'u', '0', '0', HEX[(byte >> 4) & 0x0F], HEX[byte & 0x0F]};
                ostream.write(escape, sizeof(escape));
            } else {
                ostream.put(ch);
            }
        }
        ostream.put('"');
    }

private:
    std::ostream &ostream_;
};

std::string JsonNode::Serialize(std::ostream &ostream) noexcept
{
    try {
        Serializer serializer(ostream);
        serializer.Write(*this);
        if (!ostream) {
            return "failed to write json";
        }
        return {};
    } catch (...) {
        return "failed to serialize json";
    }
}

} // namespace openDCC
} // namespace ock
