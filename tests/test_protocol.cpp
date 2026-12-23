#include "test_harness.hpp"

#include <array>
#include <cstring>
#include <vector>

#include "mgrr/online/protocol.hpp"
#include "mgrr/online/wire.hpp"

using namespace mgrr::online;

TEST_CASE(protocol_packet_roundtrip_and_tamper) {
    PacketHeader header;
    header.type = PacketType::Data;
    header.flags = kPacketFlagHasAck;
    header.sessionId = 0x12345678u;
    header.sequence = 0xABCDu;
    header.ack = 0x1357u;
    header.ackBits = 0xDEADBEEFCAFEBABEull;
    for (size_t i = 0; i < header.token.size(); ++i) {
        header.token[i] = static_cast<uint8_t>(i * 7 + 3);
    }
    std::vector<uint8_t> payload(257);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<uint8_t>((i * 31) & 0xFF);
    }

    std::vector<uint8_t> encoded;
    REQUIRE(encodePacket(header, payload.data(), payload.size(), encoded));
    CHECK_EQ(encoded.size(), kHeaderBytes + payload.size());
    CHECK(encoded.size() <= kMaxDatagramBytes);

    PacketHeader decoded;
    const uint8_t* decodedPayload = nullptr;
    size_t decodedLength = 0;
    REQUIRE(decodePacket(encoded.data(), encoded.size(), decoded, decodedPayload, decodedLength));
    CHECK_EQ(decoded.magic, kMagic);
    CHECK_EQ(decoded.version, static_cast<uint16_t>(kProtocolVersion));
    CHECK(decoded.type == PacketType::Data);
    CHECK_EQ(decoded.sessionId, header.sessionId);
    CHECK_EQ(decoded.sequence, header.sequence);
    CHECK_EQ(decoded.ack, header.ack);
    CHECK_EQ(decoded.ackBits, header.ackBits);
    CHECK_EQ(decodedLength, payload.size());
    CHECK(std::memcmp(decoded.token.data(), header.token.data(), header.token.size()) == 0);
    CHECK(std::memcmp(decodedPayload, payload.data(), payload.size()) == 0);

    std::vector<uint8_t> tampered = encoded;
    tampered[kHeaderBytes + 10] ^= 0x40;
    CHECK(!decodePacket(tampered.data(), tampered.size(), decoded, decodedPayload, decodedLength));

    tampered = encoded;
    tampered[0] ^= 0x01;
    CHECK(!decodePacket(tampered.data(), tampered.size(), decoded, decodedPayload, decodedLength));

    CHECK(!decodePacket(encoded.data(), kHeaderBytes - 1, decoded, decodedPayload, decodedLength));
    CHECK(!decodePacket(encoded.data(), encoded.size() - 1, decoded, decodedPayload, decodedLength));

    std::vector<uint8_t> oversized(kMaxDatagramBytes + 1, 0);
    CHECK(!decodePacket(oversized.data(), oversized.size(), decoded, decodedPayload, decodedLength));
    CHECK(!decodePacket(nullptr, 100, decoded, decodedPayload, decodedLength));
}

TEST_CASE(protocol_control_messages_roundtrip) {
    InputCommand input;
    input.sequence = 0xFFFFu;
    input.clientTick = 123456u;
    input.moveX = -12345;
    input.moveY = 23456;
    input.buttons = kButtonBlock | kButtonBladeHeld;
    std::vector<uint8_t> bytes;
    encodeInputCommand(input, bytes);
    InputCommand decodedInput;
    REQUIRE(decodeInputCommand(bytes.data(), bytes.size(), decodedInput));
    CHECK_EQ(decodedInput.sequence, input.sequence);
    CHECK_EQ(decodedInput.clientTick, input.clientTick);
    CHECK_EQ(decodedInput.moveX, input.moveX);
    CHECK_EQ(decodedInput.moveY, input.moveY);
    CHECK_EQ(decodedInput.buttons, input.buttons);
    CHECK(!decodeInputCommand(bytes.data(), bytes.size() - 1, decodedInput));

    ActionCommand action;
    action.actionSequence = 0xDEADBEEFu;
    action.clientTick = 77;
    action.type = ActionType::HeavyAttack;
    encodeActionCommand(action, bytes);
    ActionCommand decodedAction;
    REQUIRE(decodeActionCommand(bytes.data(), bytes.size(), decodedAction));
    CHECK_EQ(decodedAction.actionSequence, action.actionSequence);
    CHECK_EQ(decodedAction.clientTick, action.clientTick);
    CHECK(decodedAction.type == action.type);
    std::vector<uint8_t> invalidAction = bytes;
    invalidAction[8] = 0;
    CHECK(!decodeActionCommand(invalidAction.data(), invalidAction.size(), decodedAction));

    SnapshotAck ack{123, true};
    encodeSnapshotAck(ack, bytes);
    SnapshotAck decodedAck;
    REQUIRE(decodeSnapshotAck(bytes.data(), bytes.size(), decodedAck));
    CHECK_EQ(decodedAck.tick, ack.tick);
    CHECK_EQ(decodedAck.requestFull, ack.requestFull);
    CHECK(!decodeSnapshotAck(bytes.data(), bytes.size() - 1, decodedAck));
}

TEST_CASE(protocol_sequence_wrap_helpers) {
    CHECK(sequenceGreater16(0, 65535));
    CHECK(!sequenceGreater16(65535, 0));
    CHECK(sequenceGreater16(1, 0));
    CHECK(sequenceGreater16(65535, 65534));
    CHECK(sequenceGreaterOrEqual16(7, 7));
    CHECK(!sequenceGreaterOrEqual16(6, 7));
    CHECK_EQ(sequenceDistance16(0, 65535), 1);
    CHECK_EQ(sequenceDistance16(65535, 0), 65535);
    CHECK(sequenceGreater16(100, 65500));
}

TEST_CASE(protocol_data_fragment_roundtrip_and_bounds) {
    PacketHeader header;
    header.type = PacketType::Data;
    header.sessionId = 9;
    header.sequence = 33;
    DataFragmentHeader fragment;
    fragment.messageId = 4;
    fragment.order = 2;
    fragment.totalLength = 100;
    fragment.fragmentIndex = 0;
    fragment.fragmentCount = 1;
    fragment.channel = static_cast<uint8_t>(ReliableChannel::Ordered);
    fragment.innerType = static_cast<uint8_t>(GameMessageType::PlayerAction);
    std::vector<uint8_t> payload(100, 0x5A);
    std::vector<uint8_t> encoded;
    REQUIRE(encodeDataFragment(header, fragment, payload.data(), payload.size(), encoded));
    PacketHeader decodedHeader;
    const uint8_t* packetPayload = nullptr;
    size_t packetPayloadLength = 0;
    REQUIRE(decodePacket(encoded.data(), encoded.size(), decodedHeader, packetPayload,
                         packetPayloadLength));
    DataFragmentHeader decodedFragment;
    const uint8_t* decodedPayload = nullptr;
    size_t decodedPayloadLength = 0;
    REQUIRE(decodeDataFragment(packetPayload, packetPayloadLength, decodedFragment, decodedPayload,
                               decodedPayloadLength));
    CHECK_EQ(decodedFragment.messageId, fragment.messageId);
    CHECK_EQ(decodedFragment.order, fragment.order);
    CHECK_EQ(decodedFragment.totalLength, fragment.totalLength);
    CHECK_EQ(decodedFragment.fragmentCount, fragment.fragmentCount);
    CHECK_EQ(decodedPayloadLength, payload.size());
    CHECK(std::memcmp(decodedPayload, payload.data(), payload.size()) == 0);

    std::vector<uint8_t> maxPayload(kMaxDataFragmentBytes, 0x11);
    REQUIRE(encodeDataFragment(header, fragment, maxPayload.data(), maxPayload.size(), encoded));
    CHECK(encoded.size() <= kMaxDatagramBytes);
    std::vector<uint8_t> tooLargePayload(kMaxDataFragmentBytes + 1, 0x11);
    CHECK(!encodeDataFragment(header, fragment, tooLargePayload.data(), tooLargePayload.size(),
                              encoded));

    std::vector<uint8_t> body(10 + 5, 0);
    Writer writer(body.data(), body.size());
    writer.writeU16(7);
    writer.writeU16(0);
    writer.writeU16(5);
    writer.writeU8(0);
    writer.writeU8(0);
    writer.writeU8(0);
    writer.writeU8(static_cast<uint8_t>(GameMessageType::Diagnostic));
    writer.writeBytes(payload.data(), 5);
    CHECK(!decodeDataFragment(body.data(), body.size(), decodedFragment, decodedPayload,
                              decodedPayloadLength));

    body.assign(10 + 5, 0);
    Writer second(body.data(), body.size());
    second.writeU16(7);
    second.writeU16(0);
    second.writeU16(5);
    second.writeU8(0);
    second.writeU8(2);
    second.writeU8(0);
    second.writeU8(static_cast<uint8_t>(GameMessageType::Diagnostic));
    second.writeBytes(payload.data(), 5);
    CHECK(!decodeDataFragment(body.data(), body.size(), decodedFragment, decodedPayload,
                              decodedPayloadLength));

    body.assign(10 + 5, 0);
    Writer third(body.data(), body.size());
    third.writeU16(7);
    third.writeU16(0);
    third.writeU16(5);
    third.writeU8(0);
    third.writeU8(1);
    third.writeU8(0);
    third.writeU8(0);
    third.writeBytes(payload.data(), 5);
    CHECK(!decodeDataFragment(body.data(), body.size(), decodedFragment, decodedPayload,
                              decodedPayloadLength));

    CHECK(!encodePacket(header, payload.data(), kMaxDatagramBytes, encoded));
    CHECK(!encodePacket(header, nullptr, 10, encoded));
}
