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
#ifndef MF_DCC_PROF_SHORT_STRING_H
#define MF_DCC_PROF_SHORT_STRING_H

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ock {
namespace openDCC {
namespace profiling {

/**
 * @brief A 16-byte heap-backed string for profiling names.
 *
 * The object stores a pointer and a 32-bit length. It supports the common std::string-style operations needed by the
 * profiler: construction from const char* and std::string, copy/move, assignment, c_str/data, size and clear.
 */
class ShortString {
public:
    ShortString() noexcept = default;
    ShortString(const char *str) noexcept;
    explicit ShortString(const std::string &str) noexcept;
    ShortString(const ShortString &other) noexcept;
    ShortString(ShortString &&other) noexcept;
    ~ShortString();

    ShortString &operator=(const ShortString &other) noexcept;
    ShortString &operator=(ShortString &&other) noexcept;
    ShortString &operator=(const char *str) noexcept;
    ShortString &operator=(const std::string &str) noexcept;

    const char *c_str() const noexcept;
    const char *data() const noexcept;
    size_t size() const noexcept;
    bool empty() const noexcept;
    void clear() noexcept;
    void assign(const char *str) noexcept;
    void assign(const std::string &str) noexcept;

private:
    void CopyFrom(const char *str, size_t len) noexcept;

private:
    char *data_ = nullptr;
    uint32_t dataLen_ = 0;
};

__attribute__((always_inline)) inline ShortString::ShortString(const char *str) noexcept
{
    assign(str);
}

__attribute__((always_inline)) inline ShortString::ShortString(const std::string &str) noexcept
{
    CopyFrom(str.data(), str.size());
}

__attribute__((always_inline)) inline ShortString::ShortString(const ShortString &other) noexcept
{
    CopyFrom(other.data_, other.dataLen_);
}

__attribute__((always_inline)) inline ShortString::ShortString(ShortString &&other) noexcept
    : data_(other.data_), dataLen_(other.dataLen_)
{
    other.data_ = nullptr;
    other.dataLen_ = 0;
}

__attribute__((always_inline)) inline ShortString::~ShortString()
{
    std::free(data_);
}

__attribute__((always_inline)) inline ShortString &ShortString::operator=(const ShortString &other) noexcept
{
    if (this != &other) {
        CopyFrom(other.data_, other.dataLen_);
    }
    return *this;
}

__attribute__((always_inline)) inline ShortString &ShortString::operator=(ShortString &&other) noexcept
{
    if (this != &other) {
        std::free(data_);
        data_ = other.data_;
        dataLen_ = other.dataLen_;
        other.data_ = nullptr;
        other.dataLen_ = 0;
    }
    return *this;
}

__attribute__((always_inline)) inline ShortString &ShortString::operator=(const char *str) noexcept
{
    assign(str);
    return *this;
}

__attribute__((always_inline)) inline ShortString &ShortString::operator=(const std::string &str) noexcept
{
    CopyFrom(str.data(), str.size());
    return *this;
}

__attribute__((always_inline)) inline const char *ShortString::c_str() const noexcept
{
    return data_ == nullptr ? "" : data_;
}

__attribute__((always_inline)) inline const char *ShortString::data() const noexcept
{
    return c_str();
}

__attribute__((always_inline)) inline size_t ShortString::size() const noexcept
{
    return dataLen_;
}

__attribute__((always_inline)) inline bool ShortString::empty() const noexcept
{
    return dataLen_ == 0;
}

__attribute__((always_inline)) inline void ShortString::clear() noexcept
{
    dataLen_ = 0;
    if (data_ != nullptr) {
        data_[0] = '\0';
    }
}

__attribute__((always_inline)) inline void ShortString::assign(const char *str) noexcept
{
    CopyFrom(str, str == nullptr ? 0 : std::strlen(str));
}

__attribute__((always_inline)) inline void ShortString::assign(const std::string &str) noexcept
{
    CopyFrom(str.data(), str.size());
}

__attribute__((always_inline)) inline void ShortString::CopyFrom(const char *str, size_t len) noexcept
{
    if (str == nullptr || len == 0) {
        clear();
        return;
    }

    if (len > UINT32_MAX - 1) {
        return;
    }

    auto *buffer = static_cast<char *>(std::malloc(len + 1));
    if (buffer == nullptr) {
        return;
    }

    std::memcpy(buffer, str, len);
    buffer[len] = '\0';

    std::free(data_);
    data_ = buffer;
    dataLen_ = static_cast<uint32_t>(len);
}

static_assert(sizeof(ShortString) == 16, "ShortString must stay 16 bytes");

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_PROF_SHORT_STRING_H
