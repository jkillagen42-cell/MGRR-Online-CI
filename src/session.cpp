#include "mgrr/online/session.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mgrr::online {
namespace {

constexpr size_t kMaxHandshakePending = 16;
constexpr size_t kMaxNameWireLength = 32;
constexpr size_t kMaxRejectMessageLength = 64;

uint64_t randomU64() {
    uint8_t bytes[8]{};
    secureRandomBytes(bytes, sizeof(bytes));
    Reader reader(bytes, sizeof(bytes));
    uint64_t value = 0;
    reader.readU64(value);
    return value;
}

uint32_t randomU32() {
    uint8_t bytes[4]{};
    secureRandomBytes(bytes, sizeof(bytes));
    Reader reader(bytes, sizeof(bytes));
    uint32_t value = 0;
    reader.readU32(value);
    return value;
}

std::array<uint8_t, 16> randomToken() {
    std::array<uint8_t, 16> token{};
    secureRandomBytes(token.data(), token.size());
    return token;
}

bool tokenIsZero(const std::array<uint8_t, 16>& token) {
    for (uint8_t byte : token) {
        if (byte != 0) {
            return false;
        }
    }
    return true;
}

std::string sanitizeName(const std::string& input, size_t maxLength = 24) {
    std::string output;
    output.reserve(std::min(input.size(), maxLength));
    for (unsigned char character : input) {
        if (character >= 32 && character < 127 && output.size() < maxLength) {
            output.push_back(static_cast<char>(character));
        }
    }
    if (output.empty()) {
        output = "Player";
    }
    return output;
}

PacketHeader handshakeHeader(PacketType type, uint32_t sessionId = 0) {
    PacketHeader header;
    header.magic = kMagic;
    header.version = static_cast<uint16_t>(kProtocolVersion);
    header.type = type;
    header.sessionId = sessionId;
    return header;
}

bool sendRawPacket(ITransport& transport, EndpointId endpoint, const PacketHeader& header,
                   const uint8_t* payload, size_t payloadLength, Millis nowMs) {
    std::vector<uint8_t> encoded;
    if (!encodePacket(header, payload, payloadLength, encoded)) {
        return false;
    }
    return transport.send(endpoint, encoded.data(), encoded.size(), nowMs);
}

std::vector<uint8_t> authMessage(uint32_t sessionId, uint64_t clientNonce,
                                 uint64_t serverChallenge) {
    std::vector<uint8_t> message(20, 0);
    Writer writer(message.data(), message.size());
    writer.writeU32(sessionId);
    writer.writeU64(clientNonce);
    writer.writeU64(serverChallenge);
    return message;
}

std::array<uint8_t, 32> computeProof(const std::string& password, uint32_t sessionId,
                                     uint64_t clientNonce, uint64_t serverChallenge) {
    return hmacSha256(password, authMessage(sessionId, clientNonce, serverChallenge));
}

void sendReject(ITransport& transport, EndpointId endpoint, RejectReason reason,
                const std::string& message, Millis nowMs) {
    std::vector<uint8_t> payload(1 + 1 + kMaxRejectMessageLength, 0);
    Writer writer(payload.data(), payload.size());
    writer.writeU8(static_cast<uint8_t>(reason));
    writer.writeString(sanitizeName(message, kMaxRejectMessageLength), kMaxRejectMessageLength);
    payload.resize(writer.size());
    sendRawPacket(transport, endpoint, handshakeHeader(PacketType::Reject), payload.data(),
                  payload.size(), nowMs);
}

bool parseReject(const uint8_t* payload, size_t length, RejectReason& reason,
                 std::string& message) {
    if (payload == nullptr || length < 2) {
        return false;
    }
    Reader reader(payload, length);
    uint8_t rawReason = 0;
    if (!reader.readU8(rawReason) || !reader.readString(message, kMaxRejectMessageLength)) {
        return false;
    }
    reason = static_cast<RejectReason>(rawReason);
    return true;
}

class PeerLink {
public:
    using ReliableCallback = ReliableEndpoint::MessageCallback;

    PeerLink(EndpointId endpoint, PlayerId playerId, std::array<uint8_t, 16> token,
             uint32_t sessionId, ITransport& transport, ReliableCallback callback)
        : endpoint_(endpoint),
          playerId_(playerId),
          token_(token),
          sessionId_(sessionId),
          transport_(transport),
          reliable_(std::move(callback)) {}

    EndpointId endpoint() const { return endpoint_; }
    void setEndpoint(EndpointId endpoint) { endpoint_ = endpoint; }
    PlayerId playerId() const { return playerId_; }
    uint32_t rttMs() const { return rttMs_; }
    bool hasOutstandingPing() const { return hasOutstandingPing_; }
    Millis pingSentMs() const { return pingSentMs_; }
    const ReliableEndpoint& reliable() const { return reliable_; }
    ReliableEndpoint& reliable() { return reliable_; }

    uint64_t consumeSendFailures() {
        const uint64_t failures = sendFailures_;
        sendFailures_ = 0;
        return failures;
    }

    bool sendReliable(ReliableChannel channel, GameMessageType type, const uint8_t* payload,
                      size_t payloadLength) {
        return reliable_.queueMessage(channel, type, payload, payloadLength);
    }

    bool sendDirect(PacketType type, const uint8_t* payload, size_t payloadLength, Millis nowMs) {
        const PacketHeader header = makeHeader(type);
        if (!sendRawPacket(transport_, endpoint_, header, payload, payloadLength, nowMs)) {
            ++sendFailures_;
            return false;
        }
        return true;
    }

    bool sendAck(Millis nowMs) {
        return sendDirect(PacketType::Ack, nullptr, 0, nowMs);
    }

    bool flush(Millis nowMs) {
        bool allOk = true;
        auto due = reliable_.collectDue(nowMs);
        for (const auto& fragment : due) {
            PacketHeader header = makeHeader(PacketType::Data);
            header.sequence = fragment.sequence;
            std::vector<uint8_t> encoded;
            if (!encodeDataFragment(header, fragment.header, fragment.payload.data(),
                                    fragment.payload.size(), encoded) ||
                !transport_.send(endpoint_, encoded.data(), encoded.size(), nowMs)) {
                ++sendFailures_;
                allOk = false;
            }
        }
        return allOk;
    }

    void handleAck(const PacketHeader& header) {
        if ((header.flags & kPacketFlagHasAck) != 0) {
            reliable_.applyAck(header.ack, header.ackBits);
        }
    }

    bool handleData(const PacketHeader& header, const uint8_t* payload, size_t payloadLength,
                    Millis nowMs) {
        DataFragmentHeader fragment{};
        const uint8_t* fragmentPayload = nullptr;
        size_t fragmentPayloadLength = 0;
        bool valid = false;
        if (decodeDataFragment(payload, payloadLength, fragment, fragmentPayload,
                               fragmentPayloadLength)) {
            valid = reliable_.processData(header.sequence, (header.flags & kPacketFlagHasAck) != 0,
                                          header.ack, header.ackBits, fragment,
                                          fragmentPayload, fragmentPayloadLength);
        }
        sendAck(nowMs);
        return valid;
    }

    void sendPing(uint16_t nonce, Millis nowMs) {
        uint8_t payload[2]{};
        Writer writer(payload, sizeof(payload));
        writer.writeU16(nonce);
        lastPingNonce_ = nonce;
        pingSentMs_ = nowMs;
        hasOutstandingPing_ = true;
        sendDirect(PacketType::Ping, payload, sizeof(payload), nowMs);
    }

    void handlePing(const uint8_t* payload, size_t payloadLength, Millis nowMs) {
        if (payloadLength == 2) {
            sendDirect(PacketType::Pong, payload, payloadLength, nowMs);
        }
    }

    void handlePong(const uint8_t* payload, size_t payloadLength, Millis nowMs) {
        if (payloadLength != 2) {
            return;
        }
        Reader reader(payload, payloadLength);
        uint16_t nonce = 0;
        if (!reader.readU16(nonce) || !hasOutstandingPing_ || nonce != lastPingNonce_) {
            return;
        }
        if (nowMs >= pingSentMs_) {
            const uint64_t elapsed = nowMs - pingSentMs_;
            rttMs_ = static_cast<uint32_t>(
                std::min<uint64_t>(elapsed, std::numeric_limits<uint32_t>::max()));
        }
        hasOutstandingPing_ = false;
    }

private:
    PacketHeader makeHeader(PacketType type) const {
        PacketHeader header;
        header.magic = kMagic;
        header.version = static_cast<uint16_t>(kProtocolVersion);
        header.type = type;
        header.sessionId = sessionId_;
        header.token = token_;
        uint16_t ack = 0;
        uint64_t ackBits = 0;
        bool hasAck = false;
        reliable_.getAckState(ack, ackBits, hasAck);
        if (hasAck) {
            header.flags |= kPacketFlagHasAck;
            header.ack = ack;
            header.ackBits = ackBits;
        }
        return header;
    }

    EndpointId endpoint_ = kInvalidEndpoint;
    PlayerId playerId_ = kInvalidPlayer;
    std::array<uint8_t, 16> token_{};
    uint32_t sessionId_ = 0;
    ITransport& transport_;
    ReliableEndpoint reliable_;
    uint64_t sendFailures_ = 0;
    uint16_t lastPingNonce_ = 0;
    Millis pingSentMs_ = 0;
    bool hasOutstandingPing_ = false;
    uint32_t rttMs_ = 0;
};

}  // namespace

struct HostSession::Impl {
    struct Peer {
        PlayerId playerId = kInvalidPlayer;
        std::string name;
        std::array<uint8_t, 16> token{};
        uint64_t clientNonce = 0;
        uint64_t challenge = 0;
        EndpointId endpoint = kInvalidEndpoint;
        bool active = false;
        Millis disconnectedAt = 0;
        Millis lastHeardMs = 0;
        Millis lastPingSentMs = 0;
        bool hasAcceptedInput = false;
        uint16_t lastAcceptedInputSequence = 0;
        std::unique_ptr<PeerLink> link;
    };

    struct PendingHandshake {
        EndpointId endpoint = kInvalidEndpoint;
        uint64_t clientNonce = 0;
        uint64_t challenge = 0;
        uint32_t sessionId = 0;
        std::string name;
        Millis expiresAt = 0;
    };

    Impl(ITransport& transport, SessionConfig config, ISessionObserver* observer)
        : transport(transport), config(std::move(config)), observer(observer) {
        this->config.maxPlayers =
            static_cast<uint8_t>(std::clamp<int>(this->config.maxPlayers, 1, kMaxPlayers));
        this->config.playerName = sanitizeName(this->config.playerName, kMaxNameWireLength);
        this->config.hostName = sanitizeName(this->config.hostName, kMaxNameWireLength);
        this->config.password.resize(std::min<size_t>(this->config.password.size(), 128));
    }

    bool makePeerLink(Peer& peer) {
        auto callback = [this, id = peer.playerId](ReliableChannel channel, GameMessageType type,
                                                   const uint8_t* payload, size_t length) {
            if (observer != nullptr) {
                observer->onReliableMessage(id, channel, type, payload, length);
            }
        };
        peer.link = std::make_unique<PeerLink>(peer.endpoint, peer.playerId, peer.token, sessionId,
                                               transport, std::move(callback));
        return peer.link != nullptr;
    }

    Peer* findPeerById(PlayerId playerId) {
        for (auto& peer : peers) {
            if (peer->playerId == playerId) {
                return peer.get();
            }
        }
        return nullptr;
    }

    Peer* findPeerByEndpoint(EndpointId endpoint) {
        for (auto& peer : peers) {
            if (peer->endpoint == endpoint) {
                return peer.get();
            }
        }
        return nullptr;
    }

    void removePeer(PlayerId playerId) {
        peers.erase(std::remove_if(peers.begin(), peers.end(),
                                   [&](const std::unique_ptr<Peer>& peer) {
                                       return peer->playerId == playerId;
                                   }),
                    peers.end());
    }

    uint32_t remoteCapacity() const {
        return config.maxPlayers > 1 ? static_cast<uint32_t>(config.maxPlayers - 1) : 0;
    }

    void expirePeers(Millis nowMs) {
        for (auto& peer : peers) {
            if (!peer->active &&
                nowMs >= peer->disconnectedAt + config.reconnectGraceMs) {
                pendingExpirations.push_back(peer->playerId);
            }
        }
        for (PlayerId id : pendingExpirations) {
            removePeer(id);
            if (observer != nullptr) {
                observer->onPeerExpired(id);
            }
        }
        pendingExpirations.clear();
    }

    void sendChallenge(const PendingHandshake& pending, EndpointId endpoint, Millis nowMs) {
        std::vector<uint8_t> payload(64, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU32(pending.sessionId);
        writer.writeU64(pending.challenge);
        writer.writeU8(config.password.empty() ? 0 : 1);
        writer.writeString(config.hostName, kMaxNameWireLength);
        payload.resize(writer.size());
        sendRawPacket(transport, endpoint, handshakeHeader(PacketType::Challenge),
                      payload.data(), payload.size(), nowMs);
    }

    void sendWelcome(const Peer& peer, bool resumed, EndpointId endpoint, Millis nowMs) {
        std::vector<uint8_t> payload(64, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU32(peer.playerId);
        writer.writeBytes(peer.token.data(), peer.token.size());
        writer.writeU8(config.maxPlayers);
        writer.writeU8(resumed ? 1 : 0);
        writer.writeString(config.hostName, kMaxNameWireLength);
        payload.resize(writer.size());
        sendRawPacket(transport, endpoint, handshakeHeader(PacketType::Welcome, sessionId),
                      payload.data(), payload.size(), nowMs);
    }

    void handleHello(EndpointId source, const PacketHeader& header, const uint8_t* payload,
                     size_t length, Millis nowMs) {
        if (header.version != kProtocolVersion) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::VersionMismatch, "protocol version mismatch",
                       nowMs);
            return;
        }
        Reader reader(payload, length);
        uint64_t clientNonce = 0;
        std::string name;
        if (!reader.readU64(clientNonce) || !reader.readString(name, kMaxNameWireLength)) {
            ++statistics.malformedPackets;
            return;
        }
        if (Peer* existingPeer = findPeerByEndpoint(source); existingPeer != nullptr &&
            existingPeer->active) {
            return;  // Already connected from this endpoint.
        }

        auto existing = pending.find(source);
        if (existing != pending.end() && nowMs <= existing->second.expiresAt &&
            existing->second.clientNonce == clientNonce) {
            sendChallenge(existing->second, source, nowMs);
            return;
        }
        if (existing == pending.end() && pending.size() >= kMaxHandshakePending) {
            ++statistics.rateLimited;
            return;
        }

        PendingHandshake handshake;
        handshake.endpoint = source;
        handshake.clientNonce = clientNonce;
        handshake.challenge = randomU64();
        handshake.sessionId = sessionId;
        handshake.name = sanitizeName(name, kMaxNameWireLength);
        handshake.expiresAt = nowMs + config.handshakeTimeoutMs;
        pending[source] = handshake;
        sendChallenge(handshake, source, nowMs);
    }

    void handleResponse(EndpointId source, const PacketHeader& header, const uint8_t* payload,
                        size_t length, Millis nowMs) {
        if (header.version != kProtocolVersion) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::VersionMismatch, "protocol version mismatch",
                       nowMs);
            return;
        }
        Reader reader(payload, length);
        uint64_t clientNonce = 0;
        std::array<uint8_t, 32> proof{};
        std::string name;
        if (!reader.readU64(clientNonce) || !reader.readBytes(proof.data(), proof.size()) ||
            !reader.readString(name, kMaxNameWireLength)) {
            ++statistics.malformedPackets;
            return;
        }

        Peer* activePeer = findPeerByEndpoint(source);
        if (activePeer != nullptr && activePeer->active) {
            // The peer may not have received our Welcome. Re-verify the proof and resend it.
            const auto expected = computeProof(config.password, sessionId, activePeer->clientNonce,
                                               activePeer->challenge);
            if (clientNonce == activePeer->clientNonce &&
                constantTimeEqual(proof.data(), expected.data(), proof.size())) {
                sendWelcome(*activePeer, false, source, nowMs);
            }
            return;
        }

        auto pendingIt = pending.find(source);
        if (pendingIt == pending.end()) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::InvalidState, "no handshake in progress",
                       nowMs);
            return;
        }
        const PendingHandshake handshake = pendingIt->second;
        pending.erase(pendingIt);
        if (nowMs > handshake.expiresAt || clientNonce != handshake.clientNonce) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::InvalidState, "handshake expired", nowMs);
            return;
        }

        const auto expected =
            computeProof(config.password, handshake.sessionId, handshake.clientNonce,
                         handshake.challenge);
        if (!constantTimeEqual(proof.data(), expected.data(), proof.size())) {
            ++statistics.authFailures;
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::BadPassword, "authentication failed",
                       nowMs);
            return;
        }

        expirePeers(nowMs);
        if (Peer* stale = findPeerByEndpoint(source); stale != nullptr && !stale->active) {
            const PlayerId staleId = stale->playerId;
            removePeer(staleId);
            if (observer != nullptr) {
                observer->onPeerExpired(staleId);
            }
        }
        if (peers.size() >= remoteCapacity()) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::SessionFull, "session is full", nowMs);
            return;
        }

        PlayerId playerId = 0;
        for (PlayerId candidate = 2; candidate <= config.maxPlayers; ++candidate) {
            if (findPeerById(candidate) == nullptr) {
                playerId = candidate;
                break;
            }
        }
        if (playerId == 0) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::SessionFull, "no player slot", nowMs);
            return;
        }

        auto peer = std::make_unique<Peer>();
        peer->playerId = playerId;
        peer->name = handshake.name;
        peer->token = randomToken();
        while (tokenIsZero(peer->token)) {
            peer->token = randomToken();
        }
        peer->clientNonce = handshake.clientNonce;
        peer->challenge = handshake.challenge;
        peer->endpoint = source;
        peer->active = true;
        peer->lastHeardMs = nowMs;
        peer->lastPingSentMs = nowMs;
        if (!makePeerLink(*peer)) {
            sendReject(transport, source, RejectReason::InvalidState, "peer allocation failed",
                       nowMs);
            return;
        }
        Peer& stored = *peer;
        peers.push_back(std::move(peer));
        sendWelcome(stored, false, source, nowMs);
        ++statistics.handshakesAccepted;
        if (observer != nullptr) {
            observer->onPeerConnected(stored.playerId, stored.name, false);
        }
    }

    void handleResume(EndpointId source, const PacketHeader& header, const uint8_t* payload,
                      size_t length, Millis nowMs) {
        if (header.version != kProtocolVersion) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::VersionMismatch, "protocol version mismatch",
                       nowMs);
            return;
        }
        Reader reader(payload, length);
        uint32_t requestedSession = 0;
        PlayerId requestedPlayer = 0;
        std::array<uint8_t, 16> requestedToken{};
        if (!reader.readU32(requestedSession) || !reader.readU32(requestedPlayer) ||
            !reader.readBytes(requestedToken.data(), requestedToken.size())) {
            ++statistics.malformedPackets;
            return;
        }
        if (requestedSession != sessionId) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::SessionExpired, "session no longer exists",
                       nowMs);
            return;
        }
        Peer* peer = findPeerById(requestedPlayer);
        if (peer == nullptr ||
            !constantTimeEqual(peer->token.data(), requestedToken.data(), requestedToken.size())) {
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::SessionExpired, "unknown session",
                       nowMs);
            return;
        }
        if (!peer->active && nowMs >= peer->disconnectedAt + config.reconnectGraceMs) {
            const PlayerId id = peer->playerId;
            removePeer(id);
            if (observer != nullptr) {
                observer->onPeerExpired(id);
            }
            ++statistics.handshakesRejected;
            sendReject(transport, source, RejectReason::SessionExpired, "reconnect grace expired",
                       nowMs);
            return;
        }

        const bool wasActive = peer->active;
        peer->endpoint = source;
        peer->active = true;
        peer->disconnectedAt = 0;
        peer->lastHeardMs = nowMs;
        if (!makePeerLink(*peer)) {
            peer->active = false;
            sendReject(transport, source, RejectReason::InvalidState, "peer allocation failed",
                       nowMs);
            return;
        }
        sendWelcome(*peer, true, source, nowMs);
        ++statistics.handshakesAccepted;
        ++statistics.resumptions;
        if (!wasActive && observer != nullptr) {
            observer->onPeerConnected(peer->playerId, peer->name, true);
        }
    }

    void handleDisconnect(Peer& peer, const uint8_t* payload, size_t length, Millis nowMs) {
        std::string reason = "client disconnected";
        if (payload != nullptr && length >= 1) {
            Reader reader(payload, length);
            std::string text;
            if (reader.readString(text, kMaxRejectMessageLength) && !text.empty()) {
                reason = sanitizeName(text, kMaxRejectMessageLength);
            }
        }
        const PlayerId id = peer.playerId;
        if (observer != nullptr) {
            observer->onPeerDisconnected(id, reason);
        }
        removePeer(id);
        if (observer != nullptr) {
            observer->onPeerExpired(id);
        }
        (void)nowMs;
    }

    ITransport& transport;
    SessionConfig config;
    ISessionObserver* observer = nullptr;
    bool started = false;
    uint32_t sessionId = 0;
    uint16_t nextPingNonce = 1;
    std::vector<std::unique_ptr<Peer>> peers;
    std::vector<PlayerId> pendingExpirations;
    std::map<EndpointId, PendingHandshake> pending;
    SessionStatistics statistics;
};

HostSession::HostSession(ITransport& transport, SessionConfig config,
                         ISessionObserver* observer)
    : impl_(std::make_unique<Impl>(transport, std::move(config), observer)) {}

HostSession::~HostSession() { stop(); }

void HostSession::setObserver(ISessionObserver* observer) { impl_->observer = observer; }

bool HostSession::start(Millis nowMs) {
    if (impl_->started) {
        return true;
    }
    impl_->sessionId = randomU32();
    while (impl_->sessionId == 0) {
        impl_->sessionId = randomU32();
    }
    impl_->peers.clear();
    impl_->pending.clear();
    impl_->statistics = {};
    impl_->nextPingNonce = 1;
    impl_->started = true;
    impl_->transport.setReceiveCallback(
        [this](EndpointId source, const uint8_t* data, size_t length, Millis time) {
            handlePacket(source, data, length, time);
        });
    (void)nowMs;
    return true;
}

void HostSession::stop() {
    if (!impl_->started) {
        return;
    }
    impl_->transport.setReceiveCallback({});
    impl_->started = false;
    impl_->peers.clear();
    impl_->pending.clear();
}

void HostSession::update(Millis nowMs) {
    if (!impl_->started) {
        return;
    }
    for (auto it = impl_->pending.begin(); it != impl_->pending.end();) {
        if (nowMs > it->second.expiresAt) {
            it = impl_->pending.erase(it);
        } else {
            ++it;
        }
    }
    impl_->expirePeers(nowMs);

    for (auto& peerPtr : impl_->peers) {
        Impl::Peer& peer = *peerPtr;
        if (!peer.link) {
            continue;
        }
        if (!peer.active) {
            impl_->statistics.sendsFailed += peer.link->consumeSendFailures();
            continue;
        }
        if (nowMs - peer.lastHeardMs > impl_->config.connectionTimeoutMs) {
            peer.active = false;
            peer.disconnectedAt = nowMs;
            ++impl_->statistics.peerTimeouts;
            if (impl_->observer != nullptr) {
                impl_->observer->onPeerDisconnected(peer.playerId, "timeout");
            }
            impl_->statistics.sendsFailed += peer.link->consumeSendFailures();
            continue;
        }
        peer.link->flush(nowMs);
        const bool pingTimedOut = peer.link->hasOutstandingPing() &&
                                  nowMs >= peer.link->pingSentMs() + 3000;
        if ((!peer.link->hasOutstandingPing() || pingTimedOut) &&
            nowMs >= peer.lastPingSentMs + impl_->config.pingIntervalMs) {
            peer.link->sendPing(impl_->nextPingNonce++, nowMs);
            peer.lastPingSentMs = nowMs;
        }
        impl_->statistics.sendsFailed += peer.link->consumeSendFailures();
    }
}

void HostSession::handlePacket(EndpointId source, const uint8_t* data, size_t length,
                               Millis nowMs) {
    if (!impl_->started) {
        return;
    }
    ++impl_->statistics.packetsReceived;
    PacketHeader header;
    const uint8_t* payload = nullptr;
    size_t payloadLength = 0;
    if (!decodePacket(data, length, header, payload, payloadLength)) {
        ++impl_->statistics.malformedPackets;
        return;
    }
    ++impl_->statistics.packetsDecoded;

    if (header.type == PacketType::Hello) {
        impl_->handleHello(source, header, payload, payloadLength, nowMs);
        return;
    }
    if (header.type == PacketType::Response) {
        impl_->handleResponse(source, header, payload, payloadLength, nowMs);
        return;
    }
    if (header.type == PacketType::Resume) {
        impl_->handleResume(source, header, payload, payloadLength, nowMs);
        return;
    }

    Impl::Peer* peer = impl_->findPeerByEndpoint(source);
    if (peer == nullptr) {
        ++impl_->statistics.packetsRejected;
        return;
    }
    if (header.version != kProtocolVersion || header.sessionId != impl_->sessionId ||
        !constantTimeEqual(header.token.data(), peer->token.data(), peer->token.size())) {
        ++impl_->statistics.authFailures;
        ++impl_->statistics.packetsRejected;
        return;
    }
    if (!peer->active || !peer->link) {
        ++impl_->statistics.packetsRejected;
        return;
    }
    peer->lastHeardMs = nowMs;

    switch (header.type) {
        case PacketType::Ack:
            peer->link->handleAck(header);
            break;
        case PacketType::Data:
            if (!peer->link->handleData(header, payload, payloadLength, nowMs)) {
                ++impl_->statistics.malformedPackets;
            }
            break;
        case PacketType::Ping:
            peer->link->handlePing(payload, payloadLength, nowMs);
            break;
        case PacketType::Pong:
            peer->link->handlePong(payload, payloadLength, nowMs);
            break;
        case PacketType::Input: {
            InputCommand command;
            if (!decodeInputCommand(payload, payloadLength, command)) {
                ++impl_->statistics.malformedPackets;
                break;
            }
            bool accept = true;
            if (peer->hasAcceptedInput &&
                !sequenceGreater16(command.sequence, peer->lastAcceptedInputSequence)) {
                accept = false;
            }
            if (accept) {
                peer->hasAcceptedInput = true;
                peer->lastAcceptedInputSequence = command.sequence;
                if (impl_->observer != nullptr) {
                    impl_->observer->onInput(peer->playerId, command);
                }
            }
            break;
        }
        case PacketType::SnapshotAck: {
            SnapshotAck ack;
            if (!decodeSnapshotAck(payload, payloadLength, ack)) {
                ++impl_->statistics.malformedPackets;
                break;
            }
            if (impl_->observer != nullptr) {
                impl_->observer->onSnapshotAck(peer->playerId, ack);
            }
            break;
        }
        case PacketType::Disconnect:
            impl_->handleDisconnect(*peer, payload, payloadLength, nowMs);
            break;
        default:
            break;
    }
    for (auto& peerPtr : impl_->peers) {
        if (peerPtr->link) {
            impl_->statistics.sendsFailed += peerPtr->link->consumeSendFailures();
        }
    }
}

void HostSession::sendReliable(PlayerId playerId, ReliableChannel channel, GameMessageType type,
                               const uint8_t* payload, size_t payloadLength) {
    Impl::Peer* peer = impl_->findPeerById(playerId);
    if (peer == nullptr || !peer->active || !peer->link) {
        return;
    }
    peer->link->sendReliable(channel, type, payload, payloadLength);
}

void HostSession::broadcastReliable(ReliableChannel channel, GameMessageType type,
                                    const uint8_t* payload, size_t payloadLength) {
    for (auto& peerPtr : impl_->peers) {
        if (peerPtr->active && peerPtr->link) {
            peerPtr->link->sendReliable(channel, type, payload, payloadLength);
        }
    }
}

void HostSession::sendSnapshot(PlayerId playerId, const uint8_t* payload, size_t payloadLength,
                               Millis nowMs) {
    Impl::Peer* peer = impl_->findPeerById(playerId);
    if (peer == nullptr || !peer->active || !peer->link) {
        return;
    }
    peer->link->sendDirect(PacketType::Snapshot, payload, payloadLength, nowMs);
    impl_->statistics.sendsFailed += peer->link->consumeSendFailures();
}

void HostSession::sendDisconnect(PlayerId playerId, const std::string& reason, Millis nowMs) {
    Impl::Peer* peer = impl_->findPeerById(playerId);
    if (peer == nullptr || !peer->link) {
        return;
    }
    std::vector<uint8_t> payload(1 + kMaxRejectMessageLength, 0);
    Writer writer(payload.data(), payload.size());
    writer.writeString(sanitizeName(reason, kMaxRejectMessageLength), kMaxRejectMessageLength);
    payload.resize(writer.size());
    peer->link->sendDirect(PacketType::Disconnect, payload.data(), payload.size(), nowMs);
    impl_->statistics.sendsFailed += peer->link->consumeSendFailures();
}

std::vector<PeerInfo> HostSession::peers() const {
    std::vector<PeerInfo> result;
    result.reserve(impl_->peers.size());
    for (const auto& peerPtr : impl_->peers) {
        const Impl::Peer& peer = *peerPtr;
        PeerInfo info;
        info.playerId = peer.playerId;
        info.name = peer.name;
        info.endpoint = peer.endpoint;
        info.connected = peer.active;
        info.lastHeardMs = peer.lastHeardMs;
        info.reliable = peer.link ? peer.link->reliable().statistics() : ReliableStatistics{};
        info.rttMs = peer.link ? peer.link->rttMs() : 0;
        result.push_back(std::move(info));
    }
    return result;
}

std::vector<PlayerId> HostSession::activePlayerIds() const {
    std::vector<PlayerId> ids;
    for (const auto& peer : impl_->peers) {
        if (peer->active) {
            ids.push_back(peer->playerId);
        }
    }
    return ids;
}

bool HostSession::isPeerActive(PlayerId playerId) const {
    for (const auto& peer : impl_->peers) {
        if (peer->playerId == playerId) {
            return peer->active;
        }
    }
    return false;
}

const SessionStatistics& HostSession::statistics() const { return impl_->statistics; }

uint32_t HostSession::sessionId() const { return impl_->sessionId; }

struct ClientSession::Impl {
    Impl(ITransport& transport, SessionConfig config, ISessionObserver* observer)
        : transport(transport), config(std::move(config)), observer(observer) {
        this->config.playerName = sanitizeName(this->config.playerName, kMaxNameWireLength);
        this->config.hostName = sanitizeName(this->config.hostName, kMaxNameWireLength);
        this->config.password.resize(std::min<size_t>(this->config.password.size(), 128));
        this->config.handshakeRetryMs =
            std::max<uint32_t>(this->config.handshakeRetryMs, 20);
    }

    ~Impl() { transport.setReceiveCallback({}); }

    enum class HandshakePhase : uint8_t { Hello, Response };

    bool makePeerLink(Millis nowMs) {
        auto callback = [this](ReliableChannel channel, GameMessageType type,
                               const uint8_t* payload, size_t length) {
            if (observer != nullptr) {
                observer->onReliableMessage(kInvalidPlayer, channel, type, payload, length);
            }
        };
        peerLink = std::make_unique<PeerLink>(hostEndpoint, kInvalidPlayer, token, sessionId,
                                              transport, std::move(callback));
        (void)nowMs;
        return peerLink != nullptr;
    }

    void sendHello(Millis nowMs) {
        std::vector<uint8_t> payload(64, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU64(clientNonce);
        writer.writeString(config.playerName, kMaxNameWireLength);
        payload.resize(writer.size());
        sendRawPacket(transport, hostEndpoint, handshakeHeader(PacketType::Hello), payload.data(),
                      payload.size(), nowMs);
        lastHandshakeSendMs = nowMs;
    }

    void sendResponse(Millis nowMs) {
        const auto proof = computeProof(config.password, challengeSessionId, clientNonce,
                                        serverChallenge);
        std::vector<uint8_t> payload(80, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU64(clientNonce);
        writer.writeBytes(proof.data(), proof.size());
        writer.writeString(config.playerName, kMaxNameWireLength);
        payload.resize(writer.size());
        sendRawPacket(transport, hostEndpoint, handshakeHeader(PacketType::Response),
                      payload.data(), payload.size(), nowMs);
        lastHandshakeSendMs = nowMs;
    }

    void sendResume(Millis nowMs) {
        std::vector<uint8_t> payload(24, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU32(sessionId);
        writer.writeU32(localPlayerId);
        writer.writeBytes(token.data(), token.size());
        payload.resize(writer.size());
        PacketHeader header = handshakeHeader(PacketType::Resume, sessionId);
        sendRawPacket(transport, hostEndpoint, header, payload.data(), payload.size(), nowMs);
        lastHandshakeSendMs = nowMs;
    }

    void beginFreshHandshake(Millis nowMs) {
        peerLink.reset();
        state = SessionState::Handshaking;
        phase = HandshakePhase::Hello;
        sessionId = 0;
        localPlayerId = 0;
        token = {};
        clientNonce = randomU64();
        serverChallenge = 0;
        challengeSessionId = 0;
        serverName.clear();
        handshakeStartedMs = nowMs;
        lastHandshakeSendMs = 0;
        sendHello(nowMs);
    }

    void reject(RejectReason reason, const std::string& message) {
        state = SessionState::Rejected;
        peerLink.reset();
        if (observer != nullptr) {
            observer->onRejected(reason, message);
        }
    }

    void handleChallenge(const PacketHeader& header, const uint8_t* payload, size_t length,
                         Millis nowMs) {
        if (state != SessionState::Handshaking || phase != HandshakePhase::Hello) {
            return;
        }
        if (header.version != kProtocolVersion) {
            reject(RejectReason::VersionMismatch, "protocol version mismatch");
            return;
        }
        Reader reader(payload, length);
        uint32_t challengeSession = 0;
        uint64_t challenge = 0;
        uint8_t passwordRequired = 0;
        std::string hostName;
        if (!reader.readU32(challengeSession) || !reader.readU64(challenge) ||
            !reader.readU8(passwordRequired) ||
            !reader.readString(hostName, kMaxNameWireLength) || challengeSession == 0) {
            ++statistics.malformedPackets;
            return;
        }
        (void)passwordRequired;
        sessionId = challengeSession;
        challengeSessionId = challengeSession;
        serverChallenge = challenge;
        serverName = sanitizeName(hostName, kMaxNameWireLength);
        phase = HandshakePhase::Response;
        lastHandshakeSendMs = 0;
        sendResponse(nowMs);
    }

    void handleWelcome(const PacketHeader& header, const uint8_t* payload, size_t length,
                       Millis nowMs) {
        if (state != SessionState::Handshaking && state != SessionState::Reconnecting) {
            return;
        }
        if (header.version != kProtocolVersion) {
            reject(RejectReason::VersionMismatch, "protocol version mismatch");
            return;
        }
        if (header.sessionId == 0 || header.sessionId != sessionId) {
            ++statistics.packetsRejected;
            return;
        }
        Reader reader(payload, length);
        PlayerId assignedPlayer = 0;
        std::array<uint8_t, 16> assignedToken{};
        uint8_t maxPlayers = 0;
        uint8_t resumed = 0;
        std::string hostName;
        if (!reader.readU32(assignedPlayer) || !reader.readBytes(assignedToken.data(), 16) ||
            !reader.readU8(maxPlayers) || !reader.readU8(resumed) ||
            !reader.readString(hostName, kMaxNameWireLength) || assignedPlayer == 0 ||
            tokenIsZero(assignedToken)) {
            ++statistics.malformedPackets;
            return;
        }
        (void)maxPlayers;
        const bool wasReconnecting = state == SessionState::Reconnecting;
        localPlayerId = assignedPlayer;
        token = assignedToken;
        serverName = sanitizeName(hostName, kMaxNameWireLength);
        if (!makePeerLink(nowMs)) {
            reject(RejectReason::InvalidState, "peer allocation failed");
            return;
        }
        state = SessionState::Connected;
        lastHeardMs = nowMs;
        reconnectAttempts = 0;
        if (observer != nullptr) {
            observer->onConnected(localPlayerId, wasReconnecting || resumed != 0);
        }
    }

    void handleReject(const uint8_t* payload, size_t length, Millis nowMs) {
        RejectReason reason = RejectReason::InvalidState;
        std::string message = "connection rejected";
        if (!parseReject(payload, length, reason, message)) {
            ++statistics.malformedPackets;
        }
        if (state == SessionState::Reconnecting &&
            reason == RejectReason::SessionExpired && config.autoReconnect &&
            reconnectAttempts < config.maxReconnectAttempts) {
            ++reconnectAttempts;
            beginFreshHandshake(nowMs);
            return;
        }
        reject(reason, message);
    }

    void handleConnectedPacket(const PacketHeader& header, const uint8_t* payload, size_t length,
                               Millis nowMs) {
        if (header.version != kProtocolVersion || header.sessionId != sessionId ||
            !constantTimeEqual(header.token.data(), token.data(), token.size())) {
            ++statistics.authFailures;
            ++statistics.packetsRejected;
            return;
        }
        if (!peerLink) {
            ++statistics.packetsRejected;
            return;
        }
        lastHeardMs = nowMs;
        switch (header.type) {
            case PacketType::Ack:
                peerLink->handleAck(header);
                break;
            case PacketType::Data:
                if (!peerLink->handleData(header, payload, length, nowMs)) {
                    ++statistics.malformedPackets;
                }
                break;
            case PacketType::Ping:
                peerLink->handlePing(payload, length, nowMs);
                break;
            case PacketType::Pong:
                peerLink->handlePong(payload, length, nowMs);
                break;
            case PacketType::Snapshot:
                if (observer != nullptr) {
                    observer->onSnapshot(payload, length);
                }
                break;
            case PacketType::Disconnect: {
                std::string reason = "host disconnected";
                if (payload != nullptr && length >= 1) {
                    Reader reader(payload, length);
                    std::string text;
                    if (reader.readString(text, kMaxRejectMessageLength) && !text.empty()) {
                        reason = sanitizeName(text, kMaxRejectMessageLength);
                    }
                }
                state = SessionState::HostLost;
                peerLink.reset();
                if (observer != nullptr) {
                    observer->onHostLost(reason);
                }
                break;
            }
            default:
                break;
        }
    }

    ITransport& transport;
    SessionConfig config;
    ISessionObserver* observer = nullptr;
    bool started = false;
    SessionState state = SessionState::Disconnected;
    HandshakePhase phase = HandshakePhase::Hello;
    EndpointId hostEndpoint = kInvalidEndpoint;
    uint32_t sessionId = 0;
    uint32_t challengeSessionId = 0;
    PlayerId localPlayerId = kInvalidPlayer;
    std::array<uint8_t, 16> token{};
    uint64_t clientNonce = 0;
    uint64_t serverChallenge = 0;
    std::string serverName;
    Millis handshakeStartedMs = 0;
    Millis lastHandshakeSendMs = 0;
    Millis lastHeardMs = 0;
    Millis resumeDeadlineMs = 0;
    uint8_t reconnectAttempts = 0;
    std::unique_ptr<PeerLink> peerLink;
    SessionStatistics statistics;
    uint32_t rttMs = 0;
};

ClientSession::ClientSession(ITransport& transport, SessionConfig config,
                             ISessionObserver* observer)
    : impl_(std::make_unique<Impl>(transport, std::move(config), observer)) {}

ClientSession::~ClientSession() { stop(); }

void ClientSession::setObserver(ISessionObserver* observer) { impl_->observer = observer; }

bool ClientSession::start(EndpointId hostEndpoint, Millis nowMs) {
    if (hostEndpoint == kInvalidEndpoint) {
        return false;
    }
    impl_->transport.setReceiveCallback(
        [this](EndpointId source, const uint8_t* data, size_t length, Millis time) {
            handlePacket(source, data, length, time);
        });
    impl_->started = true;
    impl_->hostEndpoint = hostEndpoint;
    impl_->reconnectAttempts = 0;
    impl_->rttMs = 0;
    impl_->statistics = {};
    impl_->beginFreshHandshake(nowMs);
    return true;
}

void ClientSession::stop() {
    if (!impl_->started) {
        return;
    }
    impl_->transport.setReceiveCallback({});
    impl_->started = false;
    impl_->state = SessionState::Disconnected;
    impl_->peerLink.reset();
}

void ClientSession::update(Millis nowMs) {
    if (!impl_->started) {
        return;
    }
    switch (impl_->state) {
        case SessionState::Handshaking:
            if (nowMs >= impl_->handshakeStartedMs + impl_->config.handshakeTimeoutMs) {
                impl_->state = SessionState::TimedOut;
                impl_->peerLink.reset();
                if (impl_->observer != nullptr) {
                    impl_->observer->onDisconnected("handshake timeout");
                }
                return;
            }
            if (nowMs >= impl_->lastHandshakeSendMs + impl_->config.handshakeRetryMs) {
                if (impl_->phase == Impl::HandshakePhase::Hello) {
                    impl_->sendHello(nowMs);
                } else {
                    impl_->sendResponse(nowMs);
                }
            }
            break;
        case SessionState::Reconnecting:
            if (nowMs >= impl_->resumeDeadlineMs) {
                impl_->state = SessionState::HostLost;
                if (impl_->observer != nullptr) {
                    impl_->observer->onHostLost("reconnect timeout");
                }
                return;
            }
            if (nowMs >= impl_->lastHandshakeSendMs + impl_->config.handshakeRetryMs) {
                impl_->sendResume(nowMs);
            }
            break;
        case SessionState::Connected:
            if (nowMs >= impl_->lastHeardMs + impl_->config.connectionTimeoutMs) {
                if (impl_->config.autoReconnect && impl_->sessionId != 0 &&
                    !tokenIsZero(impl_->token)) {
                    impl_->state = SessionState::Reconnecting;
                    impl_->peerLink.reset();
                    impl_->resumeDeadlineMs = nowMs + impl_->config.reconnectTimeoutMs;
                    impl_->lastHandshakeSendMs = 0;
                    impl_->sendResume(nowMs);
                    if (impl_->observer != nullptr) {
                        impl_->observer->onDisconnected("connection timeout; reconnecting");
                    }
                } else {
                    impl_->state = SessionState::HostLost;
                    impl_->peerLink.reset();
                    if (impl_->observer != nullptr) {
                        impl_->observer->onHostLost("connection timeout");
                    }
                }
                return;
            }
            if (impl_->peerLink) {
                impl_->peerLink->flush(nowMs);
                impl_->statistics.sendsFailed += impl_->peerLink->consumeSendFailures();
                impl_->rttMs = impl_->peerLink->rttMs();
            }
            break;
        default:
            break;
    }
}

void ClientSession::handlePacket(EndpointId source, const uint8_t* data, size_t length,
                                 Millis nowMs) {
    if (!impl_->started) {
        return;
    }
    ++impl_->statistics.packetsReceived;
    PacketHeader header;
    const uint8_t* payload = nullptr;
    size_t payloadLength = 0;
    if (!decodePacket(data, length, header, payload, payloadLength)) {
        ++impl_->statistics.malformedPackets;
        return;
    }
    ++impl_->statistics.packetsDecoded;
    if (source != impl_->hostEndpoint) {
        ++impl_->statistics.packetsRejected;
        return;
    }

    if (header.type == PacketType::Reject) {
        impl_->handleReject(payload, payloadLength, nowMs);
        return;
    }
    if (header.type == PacketType::Challenge) {
        impl_->handleChallenge(header, payload, payloadLength, nowMs);
        return;
    }
    if (header.type == PacketType::Welcome) {
        impl_->handleWelcome(header, payload, payloadLength, nowMs);
        return;
    }
    if (impl_->state == SessionState::Connected) {
        impl_->handleConnectedPacket(header, payload, payloadLength, nowMs);
        return;
    }
    ++impl_->statistics.packetsRejected;
}

void ClientSession::sendInput(const InputCommand& command, Millis nowMs) {
    if (impl_->state != SessionState::Connected || !impl_->peerLink) {
        return;
    }
    std::vector<uint8_t> payload;
    encodeInputCommand(command, payload);
    impl_->peerLink->sendDirect(PacketType::Input, payload.data(), payload.size(), nowMs);
    impl_->statistics.sendsFailed += impl_->peerLink->consumeSendFailures();
}

void ClientSession::sendAction(const ActionCommand& command, Millis nowMs) {
    if (impl_->state != SessionState::Connected || !impl_->peerLink) {
        return;
    }
    std::vector<uint8_t> payload;
    encodeActionCommand(command, payload);
    if (impl_->peerLink->sendReliable(ReliableChannel::Ordered, GameMessageType::PlayerAction,
                                      payload.data(), payload.size())) {
        impl_->peerLink->flush(nowMs);
    }
    impl_->statistics.sendsFailed += impl_->peerLink->consumeSendFailures();
}

void ClientSession::sendReliable(ReliableChannel channel, GameMessageType type,
                                 const uint8_t* payload, size_t payloadLength) {
    if (impl_->state != SessionState::Connected || !impl_->peerLink) {
        return;
    }
    impl_->peerLink->sendReliable(channel, type, payload, payloadLength);
}

void ClientSession::sendSnapshotAck(const SnapshotAck& ack, Millis nowMs) {
    if (impl_->state != SessionState::Connected || !impl_->peerLink) {
        return;
    }
    std::vector<uint8_t> payload;
    encodeSnapshotAck(ack, payload);
    impl_->peerLink->sendDirect(PacketType::SnapshotAck, payload.data(), payload.size(), nowMs);
    impl_->statistics.sendsFailed += impl_->peerLink->consumeSendFailures();
}

SessionState ClientSession::state() const { return impl_->state; }
PlayerId ClientSession::localPlayerId() const { return impl_->localPlayerId; }
uint32_t ClientSession::sessionId() const { return impl_->sessionId; }
uint32_t ClientSession::rttMs() const { return impl_->rttMs; }
std::string ClientSession::serverName() const { return impl_->serverName; }
const SessionStatistics& ClientSession::statistics() const { return impl_->statistics; }

}  // namespace mgrr::online
