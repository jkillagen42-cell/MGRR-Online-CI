#include "mgrr/online/reliability.hpp"

#include <algorithm>
#include <cstring>

namespace mgrr::online {

ReliableEndpoint::ReliableEndpoint(MessageCallback callback) : callback_(std::move(callback)) {}

void ReliableEndpoint::reset() {
    inFlight_.clear();
    reassembly_ = {};
    orderedBuffer_.clear();
    expectedOrder_[0] = 0;
    expectedOrder_[1] = 0;
    nextMessageId_ = 0;
    nextOrder_[0] = 0;
    nextOrder_[1] = 0;
    nextSequence_ = 0;
    statistics_ = {};
    hasAckState_ = false;
    latestReceivedSequence_ = 0;
    ackBits_ = 0;
    hasSeenSequence_ = false;
    highestSeenSequence_ = 0;
    seenSequenceBits_.fill(0);
}

bool ReliableEndpoint::queueMessage(ReliableChannel channel, GameMessageType type,
                                     const uint8_t* payload, size_t payloadLength) {
    if (payloadLength > kMaxReliableMessageBytes ||
        (payloadLength != 0 && payload == nullptr) ||
        type == GameMessageType::Invalid ||
        (channel != ReliableChannel::Ordered && channel != ReliableChannel::Unordered)) {
        return false;
    }
    const size_t fragmentCount =
        payloadLength == 0
            ? 1
            : (payloadLength + kMaxDataFragmentBytes - 1) / kMaxDataFragmentBytes;
    if (fragmentCount == 0 || fragmentCount > 16 ||
        inFlight_.size() + fragmentCount > kMaxInFlight) {
        return false;
    }

    const uint16_t messageId = nextMessageId_++;
    const uint8_t channelIndex = static_cast<uint8_t>(channel);
    const uint16_t order = nextOrder_[channelIndex]++;
    const uint16_t totalLength = static_cast<uint16_t>(payloadLength);

    for (size_t i = 0; i < fragmentCount; ++i) {
        const size_t offset = i * kMaxDataFragmentBytes;
        const size_t length = std::min(kMaxDataFragmentBytes, payloadLength - offset);
        InFlight record;
        record.sequence = nextSequence_++;
        record.header.messageId = messageId;
        record.header.order = order;
        record.header.totalLength = totalLength;
        record.header.fragmentIndex = static_cast<uint8_t>(i);
        record.header.fragmentCount = static_cast<uint8_t>(fragmentCount);
        record.header.channel = channelIndex;
        record.header.innerType = static_cast<uint8_t>(type);
        if (length != 0) {
            record.payload.assign(payload + offset, payload + offset + length);
        }
        inFlight_.push_back(std::move(record));
    }
    ++statistics_.messagesQueued;
    return true;
}

std::vector<ReliableEndpoint::OutboundFragment> ReliableEndpoint::collectDue(Millis nowMs) {
    std::vector<OutboundFragment> due;
    for (auto& record : inFlight_) {
        const bool firstSend = record.sendCount == 0;
        if (!firstSend && nowMs - record.lastSentMs < kResendIntervalMs) {
            continue;
        }
        if (!firstSend) {
            ++statistics_.retransmits;
        }
        record.lastSentMs = nowMs;
        ++record.sendCount;
        ++statistics_.fragmentsSent;
        OutboundFragment fragment;
        fragment.sequence = record.sequence;
        fragment.header = record.header;
        fragment.payload = record.payload;
        due.push_back(std::move(fragment));
    }
    statistics_.inFlight = inFlight_.size();
    return due;
}

void ReliableEndpoint::applyAck(uint16_t ack, uint64_t ackBits) {
    inFlight_.erase(
        std::remove_if(inFlight_.begin(), inFlight_.end(), [&](const InFlight& record) {
            const uint16_t distance = sequenceDistance16(ack, record.sequence);
            if (distance == 0) {
                return true;
            }
            if (distance >= 1 && distance <= 64) {
                return (ackBits & (uint64_t(1) << (distance - 1))) != 0;
            }
            return false;
        }),
        inFlight_.end());
    statistics_.inFlight = inFlight_.size();
}

bool ReliableEndpoint::sequenceSeen(uint16_t sequence) const {
    if (!hasSeenSequence_) {
        return false;
    }
    if (sequenceGreater16(sequence, highestSeenSequence_)) {
        return false;
    }
    const uint16_t distance = sequenceDistance16(highestSeenSequence_, sequence);
    if (distance >= 512) {
        return true;
    }
    const uint16_t index = static_cast<uint16_t>(sequence & 511u);
    return (seenSequenceBits_[index >> 6] & (uint64_t(1) << (index & 63))) != 0;
}

bool ReliableEndpoint::acceptSequence(uint16_t sequence) {
    if (!hasSeenSequence_) {
        hasSeenSequence_ = true;
        highestSeenSequence_ = sequence;
        seenSequenceBits_.fill(0);
        const uint16_t index = static_cast<uint16_t>(sequence & 511u);
        seenSequenceBits_[index >> 6] |= uint64_t(1) << (index & 63);
        return true;
    }
    if (sequenceGreater16(sequence, highestSeenSequence_)) {
        const uint16_t distance = sequenceDistance16(sequence, highestSeenSequence_);
        if (distance >= 512) {
            seenSequenceBits_.fill(0);
        } else {
            for (uint16_t i = 1; i <= distance; ++i) {
                const uint16_t index = static_cast<uint16_t>((highestSeenSequence_ + i) & 511u);
                seenSequenceBits_[index >> 6] &= ~(uint64_t(1) << (index & 63));
            }
        }
        highestSeenSequence_ = sequence;
        const uint16_t index = static_cast<uint16_t>(sequence & 511u);
        seenSequenceBits_[index >> 6] |= uint64_t(1) << (index & 63);
        return true;
    }
    if (sequenceSeen(sequence)) {
        return false;
    }
    const uint16_t index = static_cast<uint16_t>(sequence & 511u);
    seenSequenceBits_[index >> 6] |= uint64_t(1) << (index & 63);
    return true;
}

void ReliableEndpoint::updateAckFromSequence(uint16_t sequence) {
    if (!hasAckState_) {
        hasAckState_ = true;
        latestReceivedSequence_ = sequence;
        ackBits_ = 0;
        return;
    }
    if (sequence == latestReceivedSequence_) {
        return;
    }
    if (sequenceGreater16(sequence, latestReceivedSequence_)) {
        const uint16_t distance = sequenceDistance16(sequence, latestReceivedSequence_);
        if (distance >= 64) {
            ackBits_ = 0;
        } else {
            ackBits_ <<= distance;
        }
        if (distance >= 1 && distance <= 64) {
            ackBits_ |= uint64_t(1) << (distance - 1);
        }
        latestReceivedSequence_ = sequence;
        return;
    }
    const uint16_t distance = sequenceDistance16(latestReceivedSequence_, sequence);
    if (distance >= 1 && distance <= 64) {
        ackBits_ |= uint64_t(1) << (distance - 1);
    }
}

void ReliableEndpoint::getAckState(uint16_t& ack, uint64_t& ackBits, bool& hasAck) const {
    hasAck = hasAckState_;
    ack = hasAckState_ ? latestReceivedSequence_ : 0;
    ackBits = hasAckState_ ? ackBits_ : 0;
}

bool ReliableEndpoint::processData(uint16_t sequence, bool hasRemoteAck, uint16_t remoteAck,
                                   uint64_t remoteAckBits, const DataFragmentHeader& fragment,
                                   const uint8_t* payload, size_t payloadLength) {
    if (hasRemoteAck) {
        applyAck(remoteAck, remoteAckBits);
    }

    updateAckFromSequence(sequence);
    if (!acceptSequence(sequence)) {
        ++statistics_.duplicatePackets;
        return true;
    }
    ++statistics_.dataPacketsAccepted;

    if (fragment.fragmentCount == 0 || fragment.fragmentCount > 16 ||
        fragment.fragmentIndex >= fragment.fragmentCount || fragment.channel > 1 ||
        fragment.innerType == static_cast<uint8_t>(GameMessageType::Invalid) ||
        fragment.totalLength > kMaxReliableMessageBytes ||
        (payloadLength != 0 && payload == nullptr)) {
        ++statistics_.invalidFragments;
        return false;
    }

    if (fragment.fragmentIndex < fragment.fragmentCount - 1 &&
        payloadLength != kMaxDataFragmentBytes) {
        ++statistics_.invalidFragments;
        return false;
    }
    const size_t offset = static_cast<size_t>(fragment.fragmentIndex) * kMaxDataFragmentBytes;
    if (offset > fragment.totalLength) {
        ++statistics_.invalidFragments;
        return false;
    }
    const size_t expectedLength =
        fragment.fragmentIndex + 1 < fragment.fragmentCount
            ? kMaxDataFragmentBytes
            : static_cast<size_t>(fragment.totalLength) - offset;
    if (payloadLength != expectedLength) {
        ++statistics_.invalidFragments;
        return false;
    }
    if (fragment.fragmentIndex < fragment.fragmentCount - 1 &&
        payloadLength == 0) {
        ++statistics_.invalidFragments;
        return false;
    }

    Reassembly* slot = nullptr;
    for (auto& candidate : reassembly_) {
        if (candidate.used && candidate.messageId == fragment.messageId) {
            slot = &candidate;
            break;
        }
    }
    if (slot == nullptr) {
        for (auto& candidate : reassembly_) {
            if (!candidate.used) {
                slot = &candidate;
                break;
            }
        }
        if (slot == nullptr) {
            ++statistics_.deliveryRejected;
            return false;
        }
        *slot = Reassembly{};
        slot->used = true;
        slot->messageId = fragment.messageId;
        slot->order = fragment.order;
        slot->totalLength = fragment.totalLength;
        slot->fragmentCount = fragment.fragmentCount;
        slot->channel = static_cast<ReliableChannel>(fragment.channel);
        slot->type = static_cast<GameMessageType>(fragment.innerType);
    } else if (slot->order != fragment.order ||
               slot->totalLength != fragment.totalLength ||
               slot->fragmentCount != fragment.fragmentCount ||
               static_cast<uint8_t>(slot->channel) != fragment.channel ||
               static_cast<uint8_t>(slot->type) != fragment.innerType) {
        ++statistics_.invalidFragments;
        return false;
    }

    const uint32_t bit = uint32_t(1) << fragment.fragmentIndex;
    if ((slot->presentMask & bit) == 0) {
        if (payloadLength != 0) {
            std::memcpy(slot->bytes.data() + offset, payload, payloadLength);
        }
        slot->presentMask |= bit;
        ++slot->receivedCount;
    }

    if (slot->receivedCount == slot->fragmentCount) {
        const ReliableChannel channel = slot->channel;
        const uint16_t order = slot->order;
        const GameMessageType type = slot->type;
        const uint16_t totalLength = slot->totalLength;
        slot->used = false;
        deliverComplete(channel, order, type, slot->bytes.data(), totalLength);
    }
    return true;
}

void ReliableEndpoint::deliverComplete(ReliableChannel channel, uint16_t order,
                                       GameMessageType type, const uint8_t* payload,
                                       size_t payloadLength) {
    if (channel == ReliableChannel::Unordered) {
        ++statistics_.messagesDelivered;
        if (callback_) {
            callback_(channel, type, payload, payloadLength);
        }
        return;
    }

    const uint16_t expected = expectedOrder_[0];
    if (order == expected) {
        expectedOrder_[0] = static_cast<uint16_t>(expected + 1);
        ++statistics_.messagesDelivered;
        if (callback_) {
            callback_(channel, type, payload, payloadLength);
        }
        flushOrdered();
        return;
    }
    if (!sequenceGreater16(order, expected)) {
        return;
    }
    for (const auto& buffered : orderedBuffer_) {
        if (buffered.order == order) {
            return;
        }
    }
    if (orderedBuffer_.size() >= kMaxOrderedBuffer) {
        ++statistics_.deliveryRejected;
        return;
    }
    CompleteMessage message;
    message.order = order;
    message.type = type;
    message.bytes.assign(payload, payload + payloadLength);
    orderedBuffer_.push_back(std::move(message));
}

void ReliableEndpoint::flushOrdered() {
    bool progress = true;
    while (progress) {
        progress = false;
        for (auto it = orderedBuffer_.begin(); it != orderedBuffer_.end(); ++it) {
            if (it->order == expectedOrder_[0]) {
                CompleteMessage message = std::move(*it);
                orderedBuffer_.erase(it);
                expectedOrder_[0] = static_cast<uint16_t>(expectedOrder_[0] + 1);
                ++statistics_.messagesDelivered;
                if (callback_) {
                    callback_(ReliableChannel::Ordered, message.type, message.bytes.data(),
                              message.bytes.size());
                }
                progress = true;
                break;
            }
        }
    }
}

}  // namespace mgrr::online
