#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "protocol.hpp"
#include "reliability.hpp"
#include "transport.hpp"
#include "types.hpp"

namespace mgrr::online {

enum class SessionState : uint8_t {
    Disconnected = 0,
    Handshaking = 1,
    Connected = 2,
    Reconnecting = 3,
    TimedOut = 4,
    Rejected = 5,
    HostLost = 6,
};

struct SessionConfig {
    std::string playerName = "Player";
    std::string password;
    std::string hostName = "MGRR-Online Host";
    uint8_t maxPlayers = 2;  // Includes the host player.
    uint32_t handshakeTimeoutMs = 5000;
    uint32_t handshakeRetryMs = 200;
    uint32_t connectionTimeoutMs = 5000;
    uint32_t reconnectGraceMs = 30000;
    uint32_t reconnectTimeoutMs = 12000;
    uint32_t pingIntervalMs = 1000;
    bool autoReconnect = true;
    uint8_t maxReconnectAttempts = 3;
};

struct SessionStatistics {
    uint64_t packetsReceived = 0;
    uint64_t packetsDecoded = 0;
    uint64_t packetsRejected = 0;
    uint64_t authFailures = 0;
    uint64_t malformedPackets = 0;
    uint64_t rateLimited = 0;
    uint64_t handshakesAccepted = 0;
    uint64_t handshakesRejected = 0;
    uint64_t peerTimeouts = 0;
    uint64_t resumptions = 0;
    uint64_t sendsFailed = 0;
};

struct PeerInfo {
    PlayerId playerId = kInvalidPlayer;
    std::string name;
    EndpointId endpoint = kInvalidEndpoint;
    bool connected = false;
    uint32_t rttMs = 0;
    Millis lastHeardMs = 0;
    ReliableStatistics reliable{};
};

class ISessionObserver {
public:
    virtual ~ISessionObserver() = default;

    virtual void onConnected(PlayerId localPlayerId, bool resumed) {
        (void)localPlayerId;
        (void)resumed;
    }
    virtual void onDisconnected(const std::string& reason) { (void)reason; }
    virtual void onHostLost(const std::string& reason) { (void)reason; }
    virtual void onRejected(RejectReason reason, const std::string& message) {
        (void)reason;
        (void)message;
    }
    virtual void onPeerConnected(PlayerId playerId, const std::string& name, bool resumed) {
        (void)playerId;
        (void)name;
        (void)resumed;
    }
    virtual void onPeerDisconnected(PlayerId playerId, const std::string& reason) {
        (void)playerId;
        (void)reason;
    }
    virtual void onPeerExpired(PlayerId playerId) { (void)playerId; }
    virtual void onReliableMessage(PlayerId sender, ReliableChannel channel, GameMessageType type,
                                   const uint8_t* payload, size_t payloadLength) {
        (void)sender;
        (void)channel;
        (void)type;
        (void)payload;
        (void)payloadLength;
    }
    virtual void onInput(PlayerId playerId, const InputCommand& command) {
        (void)playerId;
        (void)command;
    }
    virtual void onSnapshot(const uint8_t* data, size_t length) {
        (void)data;
        (void)length;
    }
    virtual void onSnapshotAck(PlayerId playerId, const SnapshotAck& ack) {
        (void)playerId;
        (void)ack;
    }
    virtual void onLog(LogLevel level, const std::string& message) {
        (void)level;
        (void)message;
    }
};

class HostSession {
public:
    HostSession(ITransport& transport, SessionConfig config, ISessionObserver* observer = nullptr);
    ~HostSession();

    bool start(Millis nowMs);
    void stop();
    void update(Millis nowMs);
    void handlePacket(EndpointId source, const uint8_t* data, size_t length, Millis nowMs);

    void setObserver(ISessionObserver* observer);
    void sendReliable(PlayerId playerId, ReliableChannel channel, GameMessageType type,
                      const uint8_t* payload, size_t payloadLength);
    void broadcastReliable(ReliableChannel channel, GameMessageType type, const uint8_t* payload,
                           size_t payloadLength);
    void sendSnapshot(PlayerId playerId, const uint8_t* payload, size_t payloadLength, Millis nowMs);
    void sendDisconnect(PlayerId playerId, const std::string& reason, Millis nowMs);

    std::vector<PeerInfo> peers() const;
    std::vector<PlayerId> activePlayerIds() const;
    bool isPeerActive(PlayerId playerId) const;
    const SessionStatistics& statistics() const;
    uint32_t sessionId() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class ClientSession {
public:
    ClientSession(ITransport& transport, SessionConfig config, ISessionObserver* observer = nullptr);
    ~ClientSession();

    bool start(EndpointId hostEndpoint, Millis nowMs);
    void stop();
    void update(Millis nowMs);
    void handlePacket(EndpointId source, const uint8_t* data, size_t length, Millis nowMs);

    void setObserver(ISessionObserver* observer);
    void sendInput(const InputCommand& command, Millis nowMs);
    void sendAction(const ActionCommand& command, Millis nowMs);
    void sendReliable(ReliableChannel channel, GameMessageType type, const uint8_t* payload,
                      size_t payloadLength);
    void sendSnapshotAck(const SnapshotAck& ack, Millis nowMs);

    SessionState state() const;
    PlayerId localPlayerId() const;
    uint32_t sessionId() const;
    uint32_t rttMs() const;
    std::string serverName() const;
    const SessionStatistics& statistics() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgrr::online
