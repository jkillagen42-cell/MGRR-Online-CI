#include "test_harness.hpp"

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

#include "mgrr/online/reliability.hpp"

using namespace mgrr::online;

namespace {

struct SimEvent {
    Millis deliverAt = 0;
    bool isAck = false;
    uint16_t sequence = 0;
    DataFragmentHeader header{};
    std::vector<uint8_t> payload;
    bool hasAck = false;
    uint16_t ack = 0;
    uint64_t ackBits = 0;
};

void deliverFragment(ReliableEndpoint& endpoint, const ReliableEndpoint::OutboundFragment& fragment,
                     bool hasAck, uint16_t ack, uint64_t ackBits) {
    const uint8_t* payload = fragment.payload.empty() ? nullptr : fragment.payload.data();
    endpoint.processData(fragment.sequence, hasAck, ack, ackBits, fragment.header, payload,
                         fragment.payload.size());
}

void sendBackAck(ReliableEndpoint& sender, ReliableEndpoint& receiver) {
    uint16_t ack = 0;
    uint64_t bits = 0;
    bool hasAck = false;
    receiver.getAckState(ack, bits, hasAck);
    if (hasAck) {
        sender.applyAck(ack, bits);
    }
}

}  // namespace

TEST_CASE(reliability_ordered_delivery_under_loss_duplication_reordering) {
    std::vector<uint8_t> delivered;
    ReliableEndpoint sender;
    ReliableEndpoint receiver([&](ReliableChannel channel, GameMessageType type,
                                  const uint8_t* payload, size_t length) {
        (void)channel;
        (void)type;
        if (length == 1) {
            delivered.push_back(payload[0]);
        }
    });

    std::mt19937_64 rng(0x5EED1234ull);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::vector<SimEvent> events;
    size_t queued = 0;
    constexpr size_t kMessages = 100;
    constexpr double kLoss = 0.20;
    constexpr double kDuplicate = 0.10;
    constexpr uint32_t kBaseLatency = 60;
    constexpr uint32_t kJitter = 140;

    auto schedule = [&](SimEvent event, Millis baseTime) {
        if (unit(rng) < kLoss) {
            return;
        }
        const uint32_t delay =
            kBaseLatency + static_cast<uint32_t>(rng() % (kJitter + 1));
        event.deliverAt = baseTime + delay;
        events.push_back(event);
        if (unit(rng) < kDuplicate) {
            SimEvent duplicate = event;
            duplicate.deliverAt += 1 + (rng() % 30);
            events.push_back(std::move(duplicate));
        }
    };

    for (Millis now = 0; now < 30000 && delivered.size() < kMessages; now += 16) {
        for (auto it = events.begin(); it != events.end();) {
            if (it->deliverAt > now) {
                ++it;
                continue;
            }
            SimEvent event = std::move(*it);
            it = events.erase(it);
            if (event.isAck) {
                sender.applyAck(event.ack, event.ackBits);
            } else {
                const bool hasAck = event.hasAck;
                const uint16_t ack = event.ack;
                const uint64_t bits = event.ackBits;
                receiver.processData(event.sequence, hasAck, ack, bits, event.header,
                                     event.payload.empty() ? nullptr : event.payload.data(),
                                     event.payload.size());
                uint16_t receiverAck = 0;
                uint64_t receiverBits = 0;
                bool receiverHasAck = false;
                receiver.getAckState(receiverAck, receiverBits, receiverHasAck);
                if (receiverHasAck) {
                    SimEvent ackEvent;
                    ackEvent.isAck = true;
                    ackEvent.hasAck = true;
                    ackEvent.sequence = event.sequence;
                    ackEvent.ack = receiverAck;
                    ackEvent.ackBits = receiverBits;
                    ackEvent.deliverAt = now + kBaseLatency +
                                         static_cast<uint32_t>(rng() % (kJitter + 1));
                    events.push_back(ackEvent);
                }
            }
        }

        while (queued < kMessages) {
            const uint8_t value = static_cast<uint8_t>(queued);
            if (!sender.queueMessage(ReliableChannel::Ordered, GameMessageType::Diagnostic,
                                      &value, 1)) {
                break;
            }
            ++queued;
        }

        const bool haveAck = sender.hasInFlight();
        (void)haveAck;
        uint16_t senderAck = 0;
        uint64_t senderBits = 0;
        bool senderHasAck = false;
        sender.getAckState(senderAck, senderBits, senderHasAck);
        auto due = sender.collectDue(now);
        for (const auto& fragment : due) {
            SimEvent event;
            event.isAck = false;
            event.sequence = fragment.sequence;
            event.header = fragment.header;
            event.payload = fragment.payload;
            event.hasAck = senderHasAck;
            event.ack = senderAck;
            event.ackBits = senderBits;
            schedule(std::move(event), now);
        }
    }

    CHECK_EQ(delivered.size(), kMessages);
    CHECK(std::is_sorted(delivered.begin(), delivered.end()));
    for (size_t i = 0; i < delivered.size(); ++i) {
        CHECK_EQ(static_cast<size_t>(delivered[i]), i);
    }
    CHECK(receiver.statistics().duplicatePackets > 0);
    CHECK(sender.statistics().retransmits > 0);
    CHECK_EQ(receiver.statistics().messagesDelivered, kMessages);
}

TEST_CASE(reliability_fragmentation_large_messages) {
    std::vector<uint8_t> delivered;
    ReliableEndpoint sender;
    ReliableEndpoint receiver([&](ReliableChannel channel, GameMessageType type,
                                  const uint8_t* payload, size_t length) {
        (void)channel;
        (void)type;
        delivered.assign(payload, payload + length);
    });

    std::vector<uint8_t> message(7000);
    for (size_t i = 0; i < message.size(); ++i) {
        message[i] = static_cast<uint8_t>((i * 17 + 5) & 0xFF);
    }
    REQUIRE(sender.queueMessage(ReliableChannel::Unordered, GameMessageType::Diagnostic,
                                message.data(), message.size()));
    const auto due = sender.collectDue(0);
    CHECK_EQ(due.size(), static_cast<size_t>(7));
    CHECK_EQ(due.front().header.fragmentCount, 7);

    std::vector<const ReliableEndpoint::OutboundFragment*> reordered;
    for (const auto& fragment : due) {
        reordered.push_back(&fragment);
    }
    std::reverse(reordered.begin(), reordered.end());

    uint16_t ack = 0;
    uint64_t bits = 0;
    bool hasAck = false;
    sender.getAckState(ack, bits, hasAck);
    for (const auto* fragment : reordered) {
        if (fragment == &due.front()) {
            continue;
        }
        deliverFragment(receiver, *fragment, hasAck, ack, bits);
    }
    CHECK(delivered.empty());
    deliverFragment(receiver, due.front(), hasAck, ack, bits);
    CHECK_EQ(delivered.size(), message.size());
    CHECK(std::equal(delivered.begin(), delivered.end(), message.begin()));
}

TEST_CASE(reliability_duplicates_malformed_and_backpressure) {
    int deliveries = 0;
    ReliableEndpoint sender;
    ReliableEndpoint receiver([&](ReliableChannel, GameMessageType, const uint8_t*, size_t) {
        ++deliveries;
    });
    uint8_t value = 42;
    REQUIRE(sender.queueMessage(ReliableChannel::Unordered, GameMessageType::Diagnostic, &value, 1));
    const auto due = sender.collectDue(0);
    REQUIRE_EQ(due.size(), static_cast<size_t>(1));
    uint16_t ack = 0;
    uint64_t bits = 0;
    bool hasAck = false;
    sender.getAckState(ack, bits, hasAck);
    deliverFragment(receiver, due.front(), hasAck, ack, bits);
    deliverFragment(receiver, due.front(), hasAck, ack, bits);
    CHECK_EQ(deliveries, 1);
    CHECK_EQ(receiver.statistics().duplicatePackets, static_cast<uint64_t>(1));
    sendBackAck(sender, receiver);
    CHECK_EQ(sender.statistics().inFlight, static_cast<size_t>(0));

    DataFragmentHeader malformed;
    malformed.messageId = 9;
    malformed.order = 0;
    malformed.totalLength = 1;
    malformed.fragmentIndex = 0;
    malformed.fragmentCount = 0;
    malformed.channel = 0;
    malformed.innerType = static_cast<uint8_t>(GameMessageType::Diagnostic);
    uint8_t byte = 1;
    CHECK(!receiver.processData(5, hasAck, ack, bits, malformed, &byte, 1));
    CHECK(receiver.statistics().invalidFragments >= 1);

    int accepted = 0;
    for (int i = 0; i < 60; ++i) {
        if (sender.queueMessage(ReliableChannel::Ordered, GameMessageType::Diagnostic, &byte, 1)) {
            ++accepted;
        }
    }
    CHECK_EQ(accepted, 48);
    std::vector<uint8_t> tooLarge(kMaxReliableMessageBytes + 1, 0);
    CHECK(!sender.queueMessage(ReliableChannel::Ordered, GameMessageType::Diagnostic,
                               tooLarge.data(), tooLarge.size()));
    CHECK(!sender.queueMessage(ReliableChannel::Ordered, GameMessageType::Invalid, &byte, 1));

    const auto allDue = sender.collectDue(0);
    CHECK_EQ(allDue.size(), static_cast<size_t>(48));
    for (const auto& fragment : allDue) {
        uint16_t senderAck = 0;
        uint64_t senderBits = 0;
        bool senderHasAck = false;
        sender.getAckState(senderAck, senderBits, senderHasAck);
        deliverFragment(receiver, fragment, senderHasAck, senderAck, senderBits);
        sendBackAck(sender, receiver);
    }
    CHECK_EQ(sender.statistics().inFlight, static_cast<size_t>(0));
    CHECK(sender.queueMessage(ReliableChannel::Ordered, GameMessageType::Diagnostic, &byte, 1));

    std::vector<uint8_t> maximum(kMaxReliableMessageBytes, 0x33);
    REQUIRE(sender.queueMessage(ReliableChannel::Unordered, GameMessageType::Diagnostic,
                                maximum.data(), maximum.size()));
    const auto maxDue = sender.collectDue(0);
    CHECK_EQ(maxDue.size(), static_cast<size_t>(8));
    CHECK_EQ(maxDue.front().header.fragmentCount, 8);
}

TEST_CASE(reliability_sequence_number_wraps_after_65536_fragments) {
    size_t delivered = 0;
    uint8_t lastValue = 0;
    ReliableEndpoint sender;
    ReliableEndpoint receiver([&](ReliableChannel, GameMessageType, const uint8_t* payload,
                                  size_t length) {
        if (length == 1) {
            lastValue = payload[0];
            ++delivered;
        }
    });
    Millis now = 0;
    constexpr size_t kMessages = 66000;
    for (size_t i = 0; i < kMessages; ++i) {
        const uint8_t value = static_cast<uint8_t>(i & 0xFF);
        REQUIRE(sender.queueMessage(ReliableChannel::Unordered, GameMessageType::Diagnostic,
                                    &value, 1));
        uint16_t senderAck = 0;
        uint64_t senderBits = 0;
        bool senderHasAck = false;
        sender.getAckState(senderAck, senderBits, senderHasAck);
        const auto due = sender.collectDue(now);
        REQUIRE_EQ(due.size(), static_cast<size_t>(1));
        deliverFragment(receiver, due.front(), senderHasAck, senderAck, senderBits);
        uint16_t receiverAck = 0;
        uint64_t receiverBits = 0;
        bool receiverHasAck = false;
        receiver.getAckState(receiverAck, receiverBits, receiverHasAck);
        REQUIRE(receiverHasAck);
        sender.applyAck(receiverAck, receiverBits);
        now += 1;
    }
    CHECK_EQ(delivered, kMessages);
    CHECK_EQ(lastValue, static_cast<uint8_t>(kMessages & 0xFF));
    CHECK_EQ(sender.statistics().inFlight, static_cast<size_t>(0));
    CHECK_EQ(receiver.statistics().messagesDelivered, static_cast<uint64_t>(kMessages));
}
