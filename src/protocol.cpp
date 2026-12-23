#include "mgrr/online/protocol.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace mgrr::online {

namespace {

constexpr size_t kCrcOffset = 40;
constexpr size_t kHeaderPrefixBytes = 40;

uint32_t crcForPacket(const uint8_t* prefix, const uint8_t* payload, size_t payloadLength) {
    std::vector<uint8_t> scratch;
    scratch.reserve(kHeaderPrefixBytes + payloadLength);
    scratch.insert(scratch.end(), prefix, prefix + kHeaderPrefixBytes);
    if (payloadLength != 0 && payload != nullptr) {
        scratch.insert(scratch.end(), payload, payload + payloadLength);
    }
    return crc32(scratch.data(), scratch.size());
}

}  // namespace

bool encodePacket(const PacketHeader& header, const uint8_t* payload, size_t payloadLength,
                  std::vector<uint8_t>& output) {
    if (payloadLength > kMaxDatagramBytes - kHeaderBytes) {
        return false;
    }
    if (payloadLength != 0 && payload == nullptr) {
        return false;
    }
    output.assign(kHeaderBytes + payloadLength, 0);
    Writer writer(output.data(), output.size());
    const bool headerOk =
        writer.writeU32(header.magic) && writer.writeU16(header.version) &&
        writer.writeU8(static_cast<uint8_t>(header.type)) && writer.writeU8(header.flags) &&
        writer.writeU32(header.sessionId) && writer.writeU16(header.sequence) &&
        writer.writeU16(header.ack) && writer.writeU64(header.ackBits) &&
        writer.writeBytes(header.token.data(), header.token.size()) && writer.writeU32(0);
    if (!headerOk) {
        return false;
    }
    if (payloadLength != 0) {
        if (!writer.writeBytes(payload, payloadLength)) {
            return false;
        }
    }
    const uint32_t checksum = crcForPacket(output.data(), payload, payloadLength);
    Writer crcWriter(output.data() + kCrcOffset, 4);
    if (!crcWriter.writeU32(checksum)) {
        return false;
    }
    return true;
}

bool decodePacket(const uint8_t* data, size_t length, PacketHeader& header,
                  const uint8_t*& payload, size_t& payloadLength) {
    if (data == nullptr || length < kHeaderBytes || length > kMaxDatagramBytes) {
        return false;
    }
    Reader reader(data, length);
    uint8_t type = 0;
    uint32_t checksum = 0;
    const bool ok = reader.readU32(header.magic) && reader.readU16(header.version) &&
                    reader.readU8(type) && reader.readU8(header.flags) &&
                    reader.readU32(header.sessionId) && reader.readU16(header.sequence) &&
                    reader.readU16(header.ack) && reader.readU64(header.ackBits) &&
                    reader.readBytes(header.token.data(), header.token.size()) &&
                    reader.readU32(checksum);
    if (!ok || header.magic != kMagic) {
        return false;
    }
    payload = data + kHeaderBytes;
    payloadLength = length - kHeaderBytes;
    const uint32_t calculated = crcForPacket(data, payload, payloadLength);
    if (calculated != checksum) {
        return false;
    }
    header.type = static_cast<PacketType>(type);
    return true;
}

bool encodeDataFragment(const PacketHeader& header, const DataFragmentHeader& fragment,
                        const uint8_t* payload, size_t payloadLength, std::vector<uint8_t>& output) {
    if (payloadLength > kMaxDataFragmentBytes) {
        return false;
    }
    if (payloadLength != 0 && payload == nullptr) {
        return false;
    }
    std::vector<uint8_t> body(10 + payloadLength);
    Writer writer(body.data(), body.size());
    const bool ok = writer.writeU16(fragment.messageId) && writer.writeU16(fragment.order) &&
                    writer.writeU16(fragment.totalLength) &&
                    writer.writeU8(fragment.fragmentIndex) && writer.writeU8(fragment.fragmentCount) &&
                    writer.writeU8(fragment.channel) && writer.writeU8(fragment.innerType);
    if (!ok) {
        return false;
    }
    if (payloadLength != 0 && !writer.writeBytes(payload, payloadLength)) {
        return false;
    }
    return encodePacket(header, body.data(), body.size(), output);
}

bool decodeDataFragment(const uint8_t* payload, size_t payloadLength, DataFragmentHeader& fragment,
                        const uint8_t*& fragmentPayload, size_t& fragmentPayloadLength) {
    if (payload == nullptr || payloadLength < 10) {
        return false;
    }
    Reader reader(payload, payloadLength);
    uint8_t channel = 0;
    uint8_t innerType = 0;
    const bool ok = reader.readU16(fragment.messageId) && reader.readU16(fragment.order) &&
                    reader.readU16(fragment.totalLength) &&
                    reader.readU8(fragment.fragmentIndex) && reader.readU8(fragment.fragmentCount) &&
                    reader.readU8(channel) && reader.readU8(innerType);
    if (!ok || fragment.fragmentCount == 0 || fragment.fragmentCount > 16 ||
        fragment.fragmentIndex >= fragment.fragmentCount ||
        fragment.totalLength > kMaxReliableMessageBytes || channel > 1 ||
        innerType == static_cast<uint8_t>(GameMessageType::Invalid)) {
        return false;
    }
    const size_t remaining = payloadLength - 10;
    const size_t offset = static_cast<size_t>(fragment.fragmentIndex) * kMaxDataFragmentBytes;
    if (offset > fragment.totalLength) {
        return false;
    }
    const size_t expectedChunks =
        fragment.totalLength == 0
            ? 1
            : (static_cast<size_t>(fragment.totalLength) + kMaxDataFragmentBytes - 1) /
                  kMaxDataFragmentBytes;
    if (expectedChunks != fragment.fragmentCount) {
        return false;
    }
    const size_t expectedLength =
        std::min(kMaxDataFragmentBytes, static_cast<size_t>(fragment.totalLength) - offset);
    if (remaining != expectedLength) {
        return false;
    }
    fragment.channel = channel;
    fragment.innerType = innerType;
    fragmentPayload = payload + 10;
    fragmentPayloadLength = remaining;
    return true;
}

void encodeInputCommand(const InputCommand& command, std::vector<uint8_t>& output) {
    output.assign(14, 0);
    Writer writer(output.data(), output.size());
    writer.writeU16(command.sequence);
    writer.writeU32(command.clientTick);
    writer.writeU16(static_cast<uint16_t>(command.moveX));
    writer.writeU16(static_cast<uint16_t>(command.moveY));
    writer.writeU32(command.buttons);
}

bool decodeInputCommand(const uint8_t* data, size_t length, InputCommand& command) {
    if (data == nullptr || length != 14) {
        return false;
    }
    Reader reader(data, length);
    uint16_t moveX = 0;
    uint16_t moveY = 0;
    const bool ok = reader.readU16(command.sequence) && reader.readU32(command.clientTick) &&
                    reader.readU16(moveX) && reader.readU16(moveY) && reader.readU32(command.buttons);
    if (!ok) {
        return false;
    }
    command.moveX = static_cast<int16_t>(moveX);
    command.moveY = static_cast<int16_t>(moveY);
    return true;
}

void encodeActionCommand(const ActionCommand& command, std::vector<uint8_t>& output) {
    output.assign(10, 0);
    Writer writer(output.data(), output.size());
    writer.writeU32(command.actionSequence);
    writer.writeU32(command.clientTick);
    writer.writeU8(static_cast<uint8_t>(command.type));
    writer.writeU8(command.reserved);
}

bool decodeActionCommand(const uint8_t* data, size_t length, ActionCommand& command) {
    if (data == nullptr || length != 10) {
        return false;
    }
    Reader reader(data, length);
    uint8_t type = 0;
    const bool ok = reader.readU32(command.actionSequence) && reader.readU32(command.clientTick) &&
                    reader.readU8(type) && reader.readU8(command.reserved);
    if (!ok || type == 0) {
        return false;
    }
    command.type = static_cast<ActionType>(type);
    return true;
}

void encodeSnapshotAck(const SnapshotAck& ack, std::vector<uint8_t>& output) {
    output.assign(5, 0);
    Writer writer(output.data(), output.size());
    writer.writeU32(ack.tick);
    writer.writeU8(ack.requestFull ? 1 : 0);
}

bool decodeSnapshotAck(const uint8_t* data, size_t length, SnapshotAck& ack) {
    if (data == nullptr || length != 5) {
        return false;
    }
    Reader reader(data, length);
    uint8_t requestFull = 0;
    if (!reader.readU32(ack.tick) || !reader.readU8(requestFull)) {
        return false;
    }
    ack.requestFull = requestFull != 0;
    return true;
}

}  // namespace mgrr::online
