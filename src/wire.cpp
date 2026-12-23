#include "mgrr/online/wire.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <random>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#endif

namespace mgrr::online {

bool Writer::writeU8(uint8_t value) {
    if (!ok_ || position_ + 1 > capacity_) {
        ok_ = false;
        return false;
    }
    data_[position_++] = value;
    return true;
}

bool Writer::writeU16(uint16_t value) {
    if (!ok_ || position_ + 2 > capacity_) {
        ok_ = false;
        return false;
    }
    data_[position_++] = static_cast<uint8_t>(value & 0xFFu);
    data_[position_++] = static_cast<uint8_t>((value >> 8) & 0xFFu);
    return true;
}

bool Writer::writeU32(uint32_t value) {
    if (!ok_ || position_ + 4 > capacity_) {
        ok_ = false;
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        data_[position_++] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }
    return true;
}

bool Writer::writeI32(int32_t value) {
    return writeU32(static_cast<uint32_t>(value));
}

bool Writer::writeU64(uint64_t value) {
    if (!ok_ || position_ + 8 > capacity_) {
        ok_ = false;
        return false;
    }
    for (int i = 0; i < 8; ++i) {
        data_[position_++] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }
    return true;
}

bool Writer::writeF32(float value) {
    uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value), "float must be 32 bits");
    std::memcpy(&bits, &value, sizeof(bits));
    return writeU32(bits);
}

bool Writer::writeBytes(const uint8_t* data, size_t length) {
    if (!ok_ || length > remaining() || (length != 0 && data == nullptr)) {
        ok_ = false;
        return false;
    }
    if (length != 0) {
        std::memcpy(data_ + position_, data, length);
        position_ += length;
    }
    return true;
}

bool Writer::writeString(const std::string& value, size_t maxLength) {
    if (value.size() > maxLength || value.size() > 255) {
        ok_ = false;
        return false;
    }
    if (!writeU8(static_cast<uint8_t>(value.size()))) {
        return false;
    }
    return writeBytes(reinterpret_cast<const uint8_t*>(value.data()), value.size());
}

bool Reader::readU8(uint8_t& value) {
    if (!ok_ || position_ + 1 > size_) {
        ok_ = false;
        return false;
    }
    value = data_[position_++];
    return true;
}

bool Reader::readU16(uint16_t& value) {
    if (!ok_ || position_ + 2 > size_) {
        ok_ = false;
        return false;
    }
    value = static_cast<uint16_t>(data_[position_]) |
            static_cast<uint16_t>(static_cast<uint16_t>(data_[position_ + 1]) << 8);
    position_ += 2;
    return true;
}

bool Reader::readU32(uint32_t& value) {
    if (!ok_ || position_ + 4 > size_) {
        ok_ = false;
        return false;
    }
    value = 0;
    for (int i = 0; i < 4; ++i) {
        value |= static_cast<uint32_t>(data_[position_ + i]) << (8 * i);
    }
    position_ += 4;
    return true;
}

bool Reader::readI32(int32_t& value) {
    uint32_t raw = 0;
    if (!readU32(raw)) {
        return false;
    }
    std::memcpy(&value, &raw, sizeof(value));
    return true;
}

bool Reader::readU64(uint64_t& value) {
    if (!ok_ || position_ + 8 > size_) {
        ok_ = false;
        return false;
    }
    value = 0;
    for (int i = 0; i < 8; ++i) {
        value |= static_cast<uint64_t>(data_[position_ + i]) << (8 * i);
    }
    position_ += 8;
    return true;
}

bool Reader::readF32(float& value) {
    uint32_t bits = 0;
    if (!readU32(bits)) {
        return false;
    }
    std::memcpy(&value, &bits, sizeof(value));
    return true;
}

bool Reader::readBytes(uint8_t* destination, size_t length) {
    if (!ok_ || length > remaining() || (length != 0 && destination == nullptr)) {
        ok_ = false;
        return false;
    }
    if (length != 0) {
        std::memcpy(destination, data_ + position_, length);
        position_ += length;
    }
    return true;
}

bool Reader::readString(std::string& value, size_t maxLength) {
    uint8_t length = 0;
    if (!readU8(length) || length > maxLength || length > remaining()) {
        ok_ = false;
        return false;
    }
    value.assign(reinterpret_cast<const char*>(data_ + position_), length);
    position_ += length;
    return true;
}

uint32_t crc32(const uint8_t* data, size_t length) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> result{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t value = i;
            for (int bit = 0; bit < 8; ++bit) {
                value = (value & 1u) != 0 ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
            }
            result[i] = value;
        }
        return result;
    }();

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < length; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

namespace {

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t rotr(uint32_t value, uint32_t bits) { return (value >> bits) | (value << (32 - bits)); }

}  // namespace

Sha256::Sha256() {
    state_[0] = 0x6a09e667u;
    state_[1] = 0xbb67ae85u;
    state_[2] = 0x3c6ef372u;
    state_[3] = 0xa54ff53au;
    state_[4] = 0x510e527fu;
    state_[5] = 0x9b05688cu;
    state_[6] = 0x1f83d9abu;
    state_[7] = 0x5be0cd19u;
}

void Sha256::transform(const uint8_t block[64]) {
    uint32_t w[64]{};
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
               (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
               (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
               static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state_[0];
    uint32_t b = state_[1];
    uint32_t c = state_[2];
    uint32_t d = state_[3];
    uint32_t e = state_[4];
    uint32_t f = state_[5];
    uint32_t g = state_[6];
    uint32_t h = state_[7];

    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + s1 + ch + kSha256K[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = s0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(const uint8_t* data, size_t length) {
    if (data == nullptr || length == 0) {
        return;
    }
    bitLength_ += static_cast<uint64_t>(length) * 8ull;
    while (length > 0) {
        size_t room = 64 - bufferLength_;
        size_t take = std::min(room, length);
        std::memcpy(buffer_ + bufferLength_, data, take);
        bufferLength_ += take;
        data += take;
        length -= take;
        if (bufferLength_ == 64) {
            transform(buffer_);
            bufferLength_ = 0;
        }
    }
}

std::array<uint8_t, 32> Sha256::finish() {
    uint64_t finalBits = bitLength_;
    uint8_t pad = 0x80;
    update(&pad, 1);
    uint8_t zero = 0;
    while (bufferLength_ != 56) {
        update(&zero, 1);
    }
    uint8_t lengthBytes[8]{};
    for (int i = 0; i < 8; ++i) {
        lengthBytes[i] = static_cast<uint8_t>((finalBits >> (56 - 8 * i)) & 0xFFu);
    }
    // Append length without changing bitLength_ again.
    for (int i = 0; i < 8; ++i) {
        buffer_[bufferLength_++] = lengthBytes[i];
        if (bufferLength_ == 64) {
            transform(buffer_);
            bufferLength_ = 0;
        }
    }

    std::array<uint8_t, 32> digest{};
    for (int i = 0; i < 8; ++i) {
        digest[i * 4] = static_cast<uint8_t>((state_[i] >> 24) & 0xFFu);
        digest[i * 4 + 1] = static_cast<uint8_t>((state_[i] >> 16) & 0xFFu);
        digest[i * 4 + 2] = static_cast<uint8_t>((state_[i] >> 8) & 0xFFu);
        digest[i * 4 + 3] = static_cast<uint8_t>(state_[i] & 0xFFu);
    }
    return digest;
}

std::array<uint8_t, 32> sha256(const uint8_t* data, size_t length) {
    Sha256 sha;
    sha.update(data, length);
    return sha.finish();
}

std::array<uint8_t, 32> hmacSha256(const uint8_t* key, size_t keyLength,
                                  const uint8_t* message, size_t messageLength) {
    uint8_t keyBlock[64]{};
    if (keyLength > 64) {
        auto hashed = sha256(key, keyLength);
        std::memcpy(keyBlock, hashed.data(), hashed.size());
    } else if (keyLength != 0 && key != nullptr) {
        std::memcpy(keyBlock, key, keyLength);
    }

    std::array<uint8_t, 64> innerPad{};
    std::array<uint8_t, 64> outerPad{};
    for (int i = 0; i < 64; ++i) {
        innerPad[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x36u);
        outerPad[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x5cu);
    }

    Sha256 inner;
    inner.update(innerPad.data(), innerPad.size());
    if (messageLength != 0 && message != nullptr) {
        inner.update(message, messageLength);
    }
    auto innerHash = inner.finish();

    Sha256 outer;
    outer.update(outerPad.data(), outerPad.size());
    outer.update(innerHash.data(), innerHash.size());
    return outer.finish();
}

std::array<uint8_t, 32> hmacSha256(const std::string& key, const std::vector<uint8_t>& message) {
    return hmacSha256(reinterpret_cast<const uint8_t*>(key.data()), key.size(),
                      message.data(), message.size());
}

bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t length) {
    uint8_t difference = 0;
    for (size_t i = 0; i < length; ++i) {
        difference |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return difference == 0;
}

void secureRandomBytes(uint8_t* destination, size_t length) {
    if (destination == nullptr || length == 0) {
        return;
    }
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, destination, static_cast<ULONG>(length),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) {
        return;
    }
#else
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (urandom.read(reinterpret_cast<char*>(destination), static_cast<std::streamsize>(length))) {
        return;
    }
#endif
    std::random_device device;
    for (size_t i = 0; i < length; ++i) {
        destination[i] = static_cast<uint8_t>(device() & 0xFFu);
    }
}

}  // namespace mgrr::online
