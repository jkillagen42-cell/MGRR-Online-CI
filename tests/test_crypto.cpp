#include "test_harness.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "mgrr/online/wire.hpp"

using namespace mgrr::online;

namespace {

std::string hex(const uint8_t* data, size_t length) {
    static const char* digits = "0123456789abcdef";
    std::string output;
    output.reserve(length * 2);
    for (size_t i = 0; i < length; ++i) {
        output.push_back(digits[data[i] >> 4]);
        output.push_back(digits[data[i] & 0x0F]);
    }
    return output;
}

std::string hex(const std::array<uint8_t, 32>& bytes) { return hex(bytes.data(), bytes.size()); }

}  // namespace

TEST_CASE(crypto_sha256_known_vectors) {
    const std::string abc = "abc";
    const auto digestAbc =
        sha256(reinterpret_cast<const uint8_t*>(abc.data()), abc.size());
    CHECK_EQ(hex(digestAbc),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    const auto digestEmpty = sha256(nullptr, 0);
    CHECK_EQ(hex(digestEmpty),
             std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));

    std::vector<uint8_t> block(1000, 0xA5);
    Sha256 incremental;
    incremental.update(block.data(), 333);
    incremental.update(block.data() + 333, 333);
    incremental.update(block.data() + 666, block.size() - 666);
    const auto incrementalDigest = incremental.finish();
    const auto oneShot = sha256(block.data(), block.size());
    CHECK_EQ(hex(incrementalDigest), hex(oneShot));
}

TEST_CASE(crypto_hmac_sha256_rfc4231) {
    std::array<uint8_t, 20> key{};
    key.fill(0x0B);
    const std::string message = "Hi There";
    const auto digest = hmacSha256(key.data(), key.size(),
                                   reinterpret_cast<const uint8_t*>(message.data()),
                                   message.size());
    CHECK_EQ(hex(digest),
             std::string("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));

    const auto emptyKeyDigest = hmacSha256(nullptr, 0, nullptr, 0);
    CHECK_EQ(emptyKeyDigest.size(), static_cast<size_t>(32));

    std::vector<uint8_t> longMessage(200, 0x3C);
    const auto computed =
        hmacSha256("unit-test-key", longMessage);
    const auto manual = hmacSha256(
        reinterpret_cast<const uint8_t*>("unit-test-key"), std::string("unit-test-key").size(),
        longMessage.data(), longMessage.size());
    CHECK_EQ(hex(computed), hex(manual));
}

TEST_CASE(crypto_crc32_known_vector) {
    const std::string input = "123456789";
    const uint32_t checksum =
        crc32(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    CHECK_EQ(checksum, 0xCBF43926u);
    CHECK_EQ(crc32(nullptr, 0), 0u);
}

TEST_CASE(crypto_constant_time_and_random) {
    std::array<uint8_t, 16> a{};
    std::array<uint8_t, 16> b{};
    for (size_t i = 0; i < a.size(); ++i) {
        a[i] = static_cast<uint8_t>(i * 9 + 1);
        b[i] = a[i];
    }
    CHECK(constantTimeEqual(a.data(), b.data(), a.size()));
    b[13] ^= 0x08;
    CHECK(!constantTimeEqual(a.data(), b.data(), a.size()));

    std::array<uint8_t, 16> tokenA{};
    std::array<uint8_t, 16> tokenB{};
    secureRandomBytes(tokenA.data(), tokenA.size());
    secureRandomBytes(tokenB.data(), tokenB.size());
    bool anyA = false;
    bool anyB = false;
    for (size_t i = 0; i < tokenA.size(); ++i) {
        anyA = anyA || tokenA[i] != 0;
        anyB = anyB || tokenB[i] != 0;
    }
    CHECK(anyA);
    CHECK(anyB);
    CHECK(tokenA != tokenB);
}
