#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "types.hpp"
#include "wire.hpp"

namespace mgrr::online {

constexpr uint8_t kPacketFlagHasAck = 0x01;

struct PacketHeader {
    uint32_t magic = kMagic;
    uint16_t version = static_cast<uint16_t>(kProtocolVersion);
    PacketType type = PacketType::Invalid;
    uint8_t flags = 0;
    uint32_t sessionId = 0;
    uint16_t sequence = 0;
    uint16_t ack = 0;
    uint64_t ackBits = 0;
    std::array<uint8_t, 16> token{};
};

struct DataFragmentHeader {
    uint16_t messageId = 0;
    uint16_t order = 0;
    uint16_t totalLength = 0;
    uint8_t fragmentIndex = 0;
    uint8_t fragmentCount = 0;
    uint8_t channel = 0;
    uint8_t innerType = 0;
};

bool encodePacket(const PacketHeader& header, const uint8_t* payload, size_t payloadLength,
                  std::vector<uint8_t>& output);
bool decodePacket(const uint8_t* data, size_t length, PacketHeader& header,
                  const uint8_t*& payload, size_t& payloadLength);

bool encodeDataFragment(const PacketHeader& header, const DataFragmentHeader& fragment,
                        const uint8_t* payload, size_t payloadLength, std::vector<uint8_t>& output);
bool decodeDataFragment(const uint8_t* payload, size_t payloadLength, DataFragmentHeader& fragment,
                        const uint8_t*& fragmentPayload, size_t& fragmentPayloadLength);

void encodeInputCommand(const InputCommand& command, std::vector<uint8_t>& output);
bool decodeInputCommand(const uint8_t* data, size_t length, InputCommand& command);

void encodeActionCommand(const ActionCommand& command, std::vector<uint8_t>& output);
bool decodeActionCommand(const uint8_t* data, size_t length, ActionCommand& command);

void encodeSnapshotAck(const SnapshotAck& ack, std::vector<uint8_t>& output);
bool decodeSnapshotAck(const uint8_t* data, size_t length, SnapshotAck& ack);

inline bool sequenceGreater16(uint16_t a, uint16_t b) {
    return static_cast<int16_t>(a - b) > 0;
}

inline bool sequenceGreaterOrEqual16(uint16_t a, uint16_t b) {
    return static_cast<int16_t>(a - b) >= 0;
}

inline uint16_t sequenceDistance16(uint16_t newer, uint16_t older) {
    return static_cast<uint16_t>(newer - older);
}

}  // namespace mgrr::online
