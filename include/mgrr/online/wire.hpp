#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "types.hpp"

namespace mgrr::online {

class Writer {
public:
    explicit Writer(uint8_t* destination, size_t capacity) : data_(destination), capacity_(capacity) {}

    bool writeU8(uint8_t value);
    bool writeU16(uint16_t value);
    bool writeU32(uint32_t value);
    bool writeI32(int32_t value);
    bool writeU64(uint64_t value);
    bool writeF32(float value);
    bool writeBytes(const uint8_t* data, size_t length);
    bool writeString(const std::string& value, size_t maxLength);

    size_t size() const { return position_; }
    size_t remaining() const { return capacity_ - position_; }
    bool ok() const { return ok_; }
    const uint8_t* data() const { return data_; }

private:
    uint8_t* data_ = nullptr;
    size_t capacity_ = 0;
    size_t position_ = 0;
    bool ok_ = true;
};

class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    bool readU8(uint8_t& value);
    bool readU16(uint16_t& value);
    bool readU32(uint32_t& value);
    bool readI32(int32_t& value);
    bool readU64(uint64_t& value);
    bool readF32(float& value);
    bool readBytes(uint8_t* destination, size_t length);
    bool readString(std::string& value, size_t maxLength);

    size_t position() const { return position_; }
    size_t remaining() const { return size_ - position_; }
    bool ok() const { return ok_; }
    bool atEnd() const { return position_ == size_; }

private:
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    size_t position_ = 0;
    bool ok_ = true;
};

uint32_t crc32(const uint8_t* data, size_t length);

class Sha256 {
public:
    Sha256();
    void update(const uint8_t* data, size_t length);
    std::array<uint8_t, 32> finish();

private:
    void transform(const uint8_t block[64]);
    uint32_t state_[8]{};
    uint64_t bitLength_ = 0;
    uint8_t buffer_[64]{};
    size_t bufferLength_ = 0;
};

std::array<uint8_t, 32> sha256(const uint8_t* data, size_t length);
std::array<uint8_t, 32> hmacSha256(const uint8_t* key, size_t keyLength,
                                  const uint8_t* message, size_t messageLength);
std::array<uint8_t, 32> hmacSha256(const std::string& key, const std::vector<uint8_t>& message);

bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t length);
void secureRandomBytes(uint8_t* destination, size_t length);

}  // namespace mgrr::online
