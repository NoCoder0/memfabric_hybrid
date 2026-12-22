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
/**
 * @file genetty_json.h
 * @brief JSON utilities of the genetty module.
 */
#ifndef MF_GENETTY_JSON_H
#define MF_GENETTY_JSON_H

#include <map>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "genetty_define.h"

namespace ock {
namespace openDCC {

enum JsonNodeType : uint8_t {
    NODE_TYPE_NULL = 0,
    NODE_TYPE_BOOLEAN,
    NODE_TYPE_INT64,
    NODE_TYPE_DOUBLE,
    NODE_TYPE_STRING,
    NODE_TYPE_ARRAY,
    NODE_TYPE_OBJECT,
};

class JsonNode;

union JsonNodeValue {
    bool booleanValue;                         /* bool value node */
    int64_t int64Value;                        /* int64 value node */
    double doubleValue;                        /* double value node */
    std::string *stringValue;                  /* string value node */
    std::vector<JsonNode> *arrayValue;         /* node value is vector */
    std::map<std::string, JsonNode> *mapValue; /* node value is a sub node */
};

class JsonNode {
public:
    static std::string Deserialize(JsonNode &node, const std::string &text) noexcept;

public:
    JsonNode() noexcept;
    JsonNode(const JsonNode &other);
    JsonNode(JsonNode &&other) noexcept;
    ~JsonNode() noexcept;

    JsonNode &operator=(const JsonNode &) = delete;
    JsonNode &operator=(JsonNode &&) = delete;

    std::string Serialize(std::ostream &ostream) noexcept;

    void PutChild(const std::string &key, const JsonNode &value) noexcept;
    JsonNode *GetChild(const std::string &key) noexcept;

    /* put a child of the given type, return false when the child cannot be stored */
    bool PutChildBoolean(const std::string &key, bool value) noexcept;
    bool PutChildInt64(const std::string &key, int64_t value) noexcept;
    bool PutChildDouble(const std::string &key, double value) noexcept;
    bool PutChildString(const std::string &key, const std::string &value) noexcept;
    bool PutChildArray(const std::string &key, std::vector<JsonNode> &&value) noexcept;
    bool PutChildNull(const std::string &key) noexcept;

    /* get a child of the given type, return false when the child is missing or of another type */
    bool GetChildBoolean(const std::string &key, bool &value) noexcept;
    bool GetChildInt64(const std::string &key, int64_t &value) noexcept;
    bool GetChildDouble(const std::string &key, double &value) noexcept;
    bool GetChildString(const std::string &key, std::string &value) noexcept;
    bool GetChildArray(const std::string &key, std::vector<JsonNode> *&value) noexcept;

    /* value setters, the old content is released before the new value is set */
    void SetBool(bool value) noexcept;
    void SetInt64(int64_t value) noexcept;
    void SetDouble(double value) noexcept;
    void SetString(const std::string &value) noexcept;
    void SetArray(std::vector<JsonNode> &&value) noexcept;

    /* value getters, a type mismatch returns the default value or nullptr */
    bool GetBoolean() const noexcept;
    int64_t GetInt64() const noexcept;
    double GetDouble() const noexcept;
    std::string GetString() const noexcept;
    std::vector<JsonNode> *GetArray() const noexcept;

    /* type checks, each one tells whether this node holds the corresponding type */
    bool IsBoolean() noexcept;
    bool IsInt64() noexcept;
    bool IsDouble() noexcept;
    bool IsString() noexcept;
    bool IsArray() noexcept;
    bool IsObject() noexcept;

private:
    class Deserializer;
    class Serializer;

    static void FreeValue(JsonNodeType type, JsonNodeValue &value) noexcept;

    void Reset() noexcept;

    JsonNodeType type_ = NODE_TYPE_NULL;
    JsonNodeValue value_;
};

inline JsonNode::JsonNode() noexcept : value_() {}

inline JsonNode::JsonNode(const JsonNode &other) : type_(other.type_), value_()
{
    /* case1: string node and other is not null */
    if (type_ == NODE_TYPE_STRING && other.value_.stringValue != nullptr) {
        value_.stringValue = new std::string(*other.value_.stringValue);
        return;
    }

    /* case2: array node and other is not null */
    if (type_ == NODE_TYPE_ARRAY && other.value_.arrayValue != nullptr) {
        value_.arrayValue = new std::vector<JsonNode>(*other.value_.arrayValue);
        return;
    }

    /* case3: sub object and other is not null */
    if (type_ == NODE_TYPE_OBJECT && other.value_.mapValue != nullptr) {
        value_.mapValue = new std::map<std::string, JsonNode>(*other.value_.mapValue);
        return;
    }

    /* case4: normal type */
    value_ = other.value_;
}

inline JsonNode::JsonNode(JsonNode &&other) noexcept : type_(other.type_), value_(other.value_)
{
    other.type_ = NODE_TYPE_NULL;
    other.value_ = JsonNodeValue{};
}

inline JsonNode::~JsonNode() noexcept
{
    FreeValue(type_, value_);
}

ALWAYS_INLINE void JsonNode::SetBool(bool value) noexcept
{
    Reset();

    type_ = NODE_TYPE_BOOLEAN;
    value_.booleanValue = value;
}

ALWAYS_INLINE void JsonNode::SetInt64(int64_t value) noexcept
{
    /* release the old content first */
    Reset();

    type_ = NODE_TYPE_INT64;
    value_.int64Value = value;
}

ALWAYS_INLINE void JsonNode::SetDouble(double value) noexcept
{
    /* release the old content first */
    Reset();

    type_ = NODE_TYPE_DOUBLE;
    value_.doubleValue = value;
}

ALWAYS_INLINE void JsonNode::SetString(const std::string &value) noexcept
{
    /* release the old content first */
    Reset();

    auto *text = new (std::nothrow) std::string(value);
    if (text == nullptr) {
        /* the node stays a null node when the copy cannot be allocated */
        return;
    }

    type_ = NODE_TYPE_STRING;
    value_.stringValue = text;
}

ALWAYS_INLINE void JsonNode::SetArray(std::vector<JsonNode> &&value) noexcept
{
    /* release the old content first */
    Reset();

    /* move the whole vector into the node */
    auto *array = new (std::nothrow) std::vector<JsonNode>(std::move(value));
    if (array == nullptr) {
        /* the node stays a null node when the copy cannot be allocated */
        return;
    }

    type_ = NODE_TYPE_ARRAY;
    value_.arrayValue = array;
}

ALWAYS_INLINE bool JsonNode::IsBoolean() noexcept
{
    return type_ == NODE_TYPE_BOOLEAN;
}

ALWAYS_INLINE bool JsonNode::IsInt64() noexcept
{
    return type_ == NODE_TYPE_INT64;
}

ALWAYS_INLINE bool JsonNode::IsDouble() noexcept
{
    return type_ == NODE_TYPE_DOUBLE;
}

ALWAYS_INLINE bool JsonNode::IsString() noexcept
{
    return type_ == NODE_TYPE_STRING;
}

ALWAYS_INLINE bool JsonNode::IsArray() noexcept
{
    return type_ == NODE_TYPE_ARRAY;
}

ALWAYS_INLINE bool JsonNode::IsObject() noexcept
{
    return type_ == NODE_TYPE_OBJECT;
}

ALWAYS_INLINE bool JsonNode::GetBoolean() const noexcept
{
    /* a node of another type has no boolean value */
    if (type_ != NODE_TYPE_BOOLEAN) {
        return false;
    }

    return value_.booleanValue;
}

ALWAYS_INLINE int64_t JsonNode::GetInt64() const noexcept
{
    /* a node of another type has no integer value */
    if (type_ != NODE_TYPE_INT64) {
        return 0;
    }

    return value_.int64Value;
}

ALWAYS_INLINE double JsonNode::GetDouble() const noexcept
{
    /* a node of another type has no double value */
    if (type_ != NODE_TYPE_DOUBLE) {
        return 0.0;
    }

    return value_.doubleValue;
}

ALWAYS_INLINE std::string JsonNode::GetString() const noexcept
{
    /* a node of another type, or a string without data, has no string value */
    if (type_ != NODE_TYPE_STRING || value_.stringValue == nullptr) {
        return {};
    }

    return *value_.stringValue;
}

ALWAYS_INLINE std::vector<JsonNode> *JsonNode::GetArray() const noexcept
{
    /* a node of another type, or an array without data, has no array value */
    if (type_ != NODE_TYPE_ARRAY || value_.arrayValue == nullptr) {
        return nullptr;
    }

    return value_.arrayValue;
}

ALWAYS_INLINE JsonNode *JsonNode::GetChild(const std::string &key) noexcept
{
    /* only an object can be looked up by key */
    if (type_ != NODE_TYPE_OBJECT || value_.mapValue == nullptr) {
        return nullptr;
    }

    /* a missing key is reported as null */
    auto iter = value_.mapValue->find(key);
    if (iter == value_.mapValue->end()) {
        return nullptr;
    }

    return &iter->second;
}

ALWAYS_INLINE void JsonNode::PutChild(const std::string &key, const JsonNode &value) noexcept
{
    /* step1: change this node into an object when it is not an object, the old content is released first */
    if (type_ != NODE_TYPE_OBJECT) {
        FreeValue(type_, value_);
        type_ = NODE_TYPE_OBJECT;
        value_ = JsonNodeValue{};
    }

    /* step2: allocate the child map for the first insertion */
    if (value_.mapValue == nullptr) {
        value_.mapValue = new (std::nothrow) std::map<std::string, JsonNode>();
        if (value_.mapValue == nullptr) {
            type_ = NODE_TYPE_NULL;
            return;
        }
    }

    /* step3: copy the source first, then replace the child, so that a child can be put into itself */
    try {
        JsonNode copy(value);
        value_.mapValue->erase(key);
        value_.mapValue->try_emplace(key, std::move(copy));
    } catch (...) {
        /* keep the previous children when the new child cannot be allocated */
    }
}

ALWAYS_INLINE bool JsonNode::PutChildBoolean(const std::string &key, bool value) noexcept
{
    JsonNode child;
    child.SetBool(value);
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::PutChildInt64(const std::string &key, int64_t value) noexcept
{
    JsonNode child;
    child.SetInt64(value);
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::PutChildDouble(const std::string &key, double value) noexcept
{
    JsonNode child;
    child.SetDouble(value);
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::PutChildString(const std::string &key, const std::string &value) noexcept
{
    JsonNode child;
    child.SetString(value);
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::PutChildArray(const std::string &key, std::vector<JsonNode> &&value) noexcept
{
    JsonNode child;
    child.SetArray(std::move(value));
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::PutChildNull(const std::string &key) noexcept
{
    JsonNode child;
    PutChild(key, child);
    return GetChild(key) != nullptr;
}

ALWAYS_INLINE bool JsonNode::GetChildBoolean(const std::string &key, bool &value) noexcept
{
    auto *child = GetChild(key);
    if (child == nullptr || !child->IsBoolean()) {
        return false;
    }

    value = child->GetBoolean();
    return true;
}

ALWAYS_INLINE bool JsonNode::GetChildInt64(const std::string &key, int64_t &value) noexcept
{
    auto *child = GetChild(key);
    if (child == nullptr || !child->IsInt64()) {
        return false;
    }

    value = child->GetInt64();
    return true;
}

ALWAYS_INLINE bool JsonNode::GetChildDouble(const std::string &key, double &value) noexcept
{
    auto *child = GetChild(key);
    if (child == nullptr || !child->IsDouble()) {
        return false;
    }

    value = child->GetDouble();
    return true;
}

ALWAYS_INLINE bool JsonNode::GetChildString(const std::string &key, std::string &value) noexcept
{
    auto *child = GetChild(key);
    if (child == nullptr || !child->IsString()) {
        return false;
    }

    value = child->GetString();
    return true;
}

ALWAYS_INLINE bool JsonNode::GetChildArray(const std::string &key, std::vector<JsonNode> *&value) noexcept
{
    auto *child = GetChild(key);
    if (child == nullptr || !child->IsArray()) {
        return false;
    }

    value = child->GetArray();
    if (value == nullptr) {
        return false;
    }

    return true;
}

inline void JsonNode::Reset() noexcept
{
    FreeValue(type_, value_);
    type_ = NODE_TYPE_NULL;
    value_ = JsonNodeValue{};
}

inline void JsonNode::FreeValue(JsonNodeType type, JsonNodeValue &value) noexcept
{
    if (type == NODE_TYPE_STRING) {
        delete value.stringValue;
        value.stringValue = nullptr;
    } else if (type == NODE_TYPE_ARRAY) {
        delete value.arrayValue;
        value.arrayValue = nullptr;
    } else if (type == NODE_TYPE_OBJECT) {
        delete value.mapValue;
        value.mapValue = nullptr;
    }

    value = JsonNodeValue{};
}

} // namespace openDCC
} // namespace ock

#endif // MF_GENETTY_JSON_H
