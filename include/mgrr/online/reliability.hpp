#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "protocol.hpp"
#include "types.hpp"

namespace mgrr::online {

struct ReliableStatistics {
    uint64_t messagesQueued = 0;
    uint64_t fragmentsSent = 0;
    uint64_t retransmits = 0;
    uint64_t dataPacketsAccepted = 0;
    uint64_t duplicatePackets = 0;
    uint64_t invalidFragments = 0;
    uint64_t messagesDelivered = 0;
    uint64_t deliveryRejected = 0;
    size_t inFlight = 0;
};

class ReliableEndpoint {
public:
    using MessageCallback =
        std::function<void(ReliableChannel channel, GameMessageType type,
                           const uint8_t* payload, size_t payloadLength)>;

    static constexpr size_t kMaxInFlight = 48;
    static constexpr size_t kMaxReassemblySlots = 12;
    static constexpr size_t kMaxOrderedBuffer = 256;
    static constexpr uint32_t kResendIntervalMs = 100;

    explicit ReliableEndpoint(MessageCallback callback = {});

    void reset();
    void setMessageCallback(MessageCallback callback) { callback_ = std::move(callback); }

    bool queueMessage(ReliableChannel channel, GameMessageType type, const uint8_t* payload,
                      size_t payloadLength);

    struct OutboundFragment {
        uint16_t sequence = 0;
        DataFragmentHeader header{};
        std::vector<uint8_t> payload;
    };
    std::vector<OutboundFragment> collectDue(Millis nowMs);

    // Processes a reliable Data packet, including its piggybacked acknowledgement.
    // Returns false only when the fragment metadata or payload is malformed.
    bool processData(uint16_t sequence, bool hasRemoteAck, uint16_t remoteAck,
                     uint64_t remoteAckBits, const DataFragmentHeader& fragment,
                     const uint8_t* payload, size_t payloadLength);

    void applyAck(uint16_t ack, uint64_t ackBits);
    void getAckState(uint16_t& ack, uint64_t& ackBits, bool& hasAck) const;

    const ReliableStatistics& statistics() const { return statistics_; }
    bool hasInFlight() const { return !inFlight_.empty(); }

private:
    struct InFlight {
        uint16_t sequence = 0;
        DataFragmentHeader header{};
        std::vector<uint8_t> payload;
        Millis lastSentMs = 0;
        uint32_t sendCount = 0;
    };

    struct Reassembly {
        bool used = false;
        bool delivered = false;
        uint16_t messageId = 0;
        uint16_t order = 0;
        uint16_t totalLength = 0;
        uint8_t fragmentCount = 0;
        uint8_t receivedCount = 0;
        ReliableChannel channel = ReliableChannel::Ordered;
        GameMessageType type = GameMessageType::Invalid;
        uint32_t presentMask = 0;
        std::array<uint8_t, kMaxReliableMessageBytes> bytes{};
    };

    struct CompleteMessage {
        uint16_t order = 0;
        GameMessageType type = GameMessageType::Invalid;
        std::vector<uint8_t> bytes;
    };

    bool sequenceSeen(uint16_t sequence) const;
    bool acceptSequence(uint16_t sequence);
    void updateAckFromSequence(uint16_t sequence);
    void deliverComplete(ReliableChannel channel, uint16_t order, GameMessageType type,
                         const uint8_t* payload, size_t payloadLength);
    void flushOrdered();

    MessageCallback callback_;
    std::vector<InFlight> inFlight_;
    std::array<Reassembly, kMaxReassemblySlots> reassembly_{};
    std::vector<CompleteMessage> orderedBuffer_;
    uint16_t expectedOrder_[2]{0, 0};
    uint16_t nextMessageId_ = 0;
    uint16_t nextOrder_[2]{0, 0};
    uint16_t nextSequence_ = 0;
    ReliableStatistics statistics_;

    bool hasAckState_ = false;
    uint16_t latestReceivedSequence_ = 0;
    uint64_t ackBits_ = 0;

    bool hasSeenSequence_ = false;
    uint16_t highestSeenSequence_ = 0;
    std::array<uint64_t, 8> seenSequenceBits_{};
};

}  // namespace mgrr::online
