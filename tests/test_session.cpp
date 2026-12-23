#include "test_harness.hpp"

#include <array>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "mgrr/online/protocol.hpp"
#include "mgrr/online/session.hpp"
#include "mgrr/online/transport.hpp"
#include "mgrr/online/wire.hpp"

using namespace mgrr::online;

namespace {

struct RecordingObserver : ISessionObserver {
    struct ConnectedEvent {
        PlayerId playerId = 0;
        bool resumed = false;
    };
    struct PeerEvent {
        PlayerId playerId = 0;
        std::string name;
        bool resumed = false;
    };
    struct ReliableEvent {
        PlayerId sender = 0;
        ReliableChannel channel = ReliableChannel::Ordered;
        GameMessageType type = GameMessageType::Invalid;
        std::vector<uint8_t> payload;
    };
    struct RejectEvent {
        RejectReason reason = RejectReason::None;
        std::string message;
    };

    std::vector<ConnectedEvent> connected;
    std::vector<PeerEvent> peersConnected;
    std::vector<PlayerId> peersDisconnected;
    std::vector<PlayerId> peersExpired;
    std::vector<ReliableEvent> reliable;
    std::vector<InputCommand> inputs;
    std::vector<SnapshotAck> snapshotAcks;
    std::vector<RejectEvent> rejects;
    std::vector<std::string> hostLost;
    std::vector<std::string> disconnects;

    void onConnected(PlayerId playerId, bool resumed) override {
        connected.push_back({playerId, resumed});
    }
    void onDisconnected(const std::string& reason) override { disconnects.push_back(reason); }
    void onHostLost(const std::string& reason) override { hostLost.push_back(reason); }
    void onRejected(RejectReason reason, const std::string& message) override {
        rejects.push_back({reason, message});
    }
    void onPeerConnected(PlayerId playerId, const std::string& name, bool resumed) override {
        peersConnected.push_back({playerId, name, resumed});
    }
    void onPeerDisconnected(PlayerId playerId, const std::string&) override {
        peersDisconnected.push_back(playerId);
    }
    void onPeerExpired(PlayerId playerId) override { peersExpired.push_back(playerId); }
    void onReliableMessage(PlayerId sender, ReliableChannel channel, GameMessageType type,
                           const uint8_t* payload, size_t length) override {
        reliable.push_back({sender, channel, type, std::vector<uint8_t>(payload, payload + length)});
    }
    void onInput(PlayerId, const InputCommand& command) override { inputs.push_back(command); }
    void onSnapshotAck(PlayerId, const SnapshotAck& ack) override { snapshotAcks.push_back(ack); }
};

struct PairFixture {
    VirtualNetwork network;
    EndpointId hostNode = kInvalidEndpoint;
    EndpointId clientNode = kInvalidEndpoint;
    std::unique_ptr<ITransport> hostTransport;
    std::unique_ptr<ITransport> clientTransport;
    RecordingObserver hostObserver;
    RecordingObserver clientObserver;
    std::unique_ptr<HostSession> host;
    std::unique_ptr<ClientSession> client;
    Millis now = 0;

    explicit PairFixture(const SessionConfig& hostConfig, const SessionConfig& clientConfig,
                         uint64_t seed = 1)
        : network(seed) {
        hostNode = network.addNode();
        clientNode = network.addNode();
        hostTransport = network.makeTransport(hostNode);
        clientTransport = network.makeTransport(clientNode);
        host = std::make_unique<HostSession>(*hostTransport, hostConfig, &hostObserver);
        client = std::make_unique<ClientSession>(*clientTransport, clientConfig, &clientObserver);
    }

    void start() {
        host->start(now);
        client->start(hostNode, now);
    }

    void step() {
        hostTransport->update(now);
        clientTransport->update(now);
        host->update(now);
        client->update(now);
        now += 16;
    }

    void pump(Millis durationMs) {
        const Millis end = now + durationMs;
        while (now < end) {
            step();
        }
    }
};

SessionConfig hostConfigDefaults() {
    SessionConfig config;
    config.playerName = "Host";
    config.hostName = "Host";
    config.maxPlayers = 2;
    config.handshakeTimeoutMs = 1500;
    config.connectionTimeoutMs = 600;
    config.reconnectGraceMs = 5000;
    config.reconnectTimeoutMs = 4000;
    config.pingIntervalMs = 200;
    return config;
}

SessionConfig clientConfigDefaults() {
    SessionConfig config;
    config.playerName = "Client";
    config.maxPlayers = 2;
    config.handshakeTimeoutMs = 1500;
    config.connectionTimeoutMs = 600;
    config.reconnectGraceMs = 5000;
    config.reconnectTimeoutMs = 4000;
    config.pingIntervalMs = 200;
    config.autoReconnect = true;
    return config;
}

}  // namespace

TEST_CASE(session_udp_loopback_handshake_and_fragmentation) {
    auto realNowMs = []() {
        return static_cast<Millis>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                       std::chrono::steady_clock::now().time_since_epoch())
                                       .count());
    };
    UdpTransport hostTransport;
    REQUIRE(hostTransport.start(0));
    REQUIRE(hostTransport.boundPort() != 0);
    UdpTransport clientTransport;
    REQUIRE(clientTransport.start(0));

    SessionConfig hostConfig = hostConfigDefaults();
    hostConfig.connectionTimeoutMs = 2000;
    hostConfig.handshakeTimeoutMs = 3000;
    hostConfig.pingIntervalMs = 200;
    SessionConfig clientConfig = clientConfigDefaults();
    clientConfig.connectionTimeoutMs = 2000;
    clientConfig.handshakeTimeoutMs = 3000;
    clientConfig.pingIntervalMs = 200;
    RecordingObserver hostObserver;
    RecordingObserver clientObserver;
    HostSession host(hostTransport, hostConfig, &hostObserver);
    ClientSession client(clientTransport, clientConfig, &clientObserver);

    const Millis start = realNowMs();
    host.start(start);
    const EndpointId hostEndpoint =
        clientTransport.resolve("127.0.0.1", hostTransport.boundPort(), start);
    REQUIRE(hostEndpoint != kInvalidEndpoint);
    client.start(hostEndpoint, start);

    auto pumpUntil = [&](auto predicate, Millis timeoutMs) {
        const Millis deadline = realNowMs() + timeoutMs;
        while (realNowMs() < deadline) {
            const Millis now = realNowMs();
            hostTransport.update(now);
            clientTransport.update(now);
            host.update(now);
            client.update(now);
            if (predicate()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return predicate();
    };

    REQUIRE(pumpUntil([&] { return client.state() == SessionState::Connected; }, 3000));
    REQUIRE(pumpUntil([&] { return host.activePlayerIds().size() == 1; }, 1000));

    std::vector<uint8_t> payload(3000);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<uint8_t>((i * 11 + 3) & 0xFF);
    }
    host.sendReliable(2, ReliableChannel::Ordered, GameMessageType::Diagnostic, payload.data(),
                      payload.size());
    REQUIRE(pumpUntil(
        [&] {
            return !clientObserver.reliable.empty() &&
                   clientObserver.reliable.back().payload == payload;
        },
        3000));

    std::vector<uint8_t> reply(2500, 0x6B);
    client.sendReliable(ReliableChannel::Ordered, GameMessageType::Diagnostic, reply.data(),
                        reply.size());
    REQUIRE(pumpUntil(
        [&] {
            return !hostObserver.reliable.empty() &&
                   hostObserver.reliable.back().payload == reply;
        },
        3000));

    client.stop();
    host.stop();
    clientTransport.stop();
    hostTransport.stop();
}

TEST_CASE(session_handshake_and_authenticated_messages) {
    SessionConfig hostConfig = hostConfigDefaults();
    hostConfig.password = "correct-horse";
    SessionConfig clientConfig = clientConfigDefaults();
    clientConfig.password = "correct-horse";
    PairFixture pair(hostConfig, clientConfig, 7);
    pair.start();
    pair.pump(1000);

    REQUIRE(pair.client->state() == SessionState::Connected);
    CHECK_EQ(pair.client->localPlayerId(), static_cast<PlayerId>(2));
    CHECK_EQ(pair.client->sessionId(), pair.host->sessionId());
    CHECK_EQ(pair.host->activePlayerIds().size(), static_cast<size_t>(1));
    CHECK_EQ(pair.hostObserver.peersConnected.size(), static_cast<size_t>(1));
    CHECK_EQ(pair.clientObserver.connected.size(), static_cast<size_t>(1));
    CHECK(!pair.clientObserver.connected.front().resumed);

    std::vector<uint8_t> hostPayload(50, 0x5A);
    pair.host->sendReliable(2, ReliableChannel::Ordered, GameMessageType::PlayerAction,
                            hostPayload.data(), hostPayload.size());
    pair.pump(400);
    REQUIRE_EQ(pair.clientObserver.reliable.size(), static_cast<size_t>(1));
    CHECK(pair.clientObserver.reliable.front().channel == ReliableChannel::Ordered);
    CHECK(pair.clientObserver.reliable.front().type == GameMessageType::PlayerAction);
    CHECK(pair.clientObserver.reliable.front().payload == hostPayload);

    ActionCommand action;
    action.actionSequence = 1;
    action.clientTick = 9;
    action.type = ActionType::Attack;
    pair.client->sendAction(action, pair.now);
    pair.pump(400);
    REQUIRE_EQ(pair.hostObserver.reliable.size(), static_cast<size_t>(1));
    ActionCommand decodedAction;
    REQUIRE(decodeActionCommand(pair.hostObserver.reliable.front().payload.data(),
                                pair.hostObserver.reliable.front().payload.size(), decodedAction));
    CHECK_EQ(decodedAction.actionSequence, action.actionSequence);
    CHECK(decodedAction.type == ActionType::Attack);

    InputCommand input;
    input.sequence = 7;
    input.moveX = 1234;
    input.moveY = -4321;
    input.buttons = kButtonBlock;
    pair.client->sendInput(input, pair.now);
    pair.pump(200);
    REQUIRE_EQ(pair.hostObserver.inputs.size(), static_cast<size_t>(1));
    CHECK_EQ(pair.hostObserver.inputs.front().sequence, static_cast<uint16_t>(7));
    CHECK_EQ(pair.hostObserver.inputs.front().moveX, static_cast<int16_t>(1234));

    input.sequence = 6;
    pair.client->sendInput(input, pair.now);
    pair.pump(200);
    CHECK_EQ(pair.hostObserver.inputs.size(), static_cast<size_t>(1));
    input.sequence = 8;
    pair.client->sendInput(input, pair.now);
    pair.pump(200);
    CHECK_EQ(pair.hostObserver.inputs.size(), static_cast<size_t>(2));

    pair.client->sendSnapshotAck(SnapshotAck{123, true}, pair.now);
    pair.pump(200);
    REQUIRE_EQ(pair.hostObserver.snapshotAcks.size(), static_cast<size_t>(1));
    CHECK_EQ(pair.hostObserver.snapshotAcks.front().tick, static_cast<Tick>(123));
    CHECK(pair.hostObserver.snapshotAcks.front().requestFull);

    VirtualNetworkConditions lossy;
    lossy.latencyMs = 40;
    lossy.jitterMs = 60;
    lossy.loss = 0.20;
    lossy.duplication = 0.10;
    pair.network.setConditions(lossy);
    std::vector<uint8_t> large(3000);
    for (size_t i = 0; i < large.size(); ++i) {
        large[i] = static_cast<uint8_t>((i * 7 + 1) & 0xFF);
    }
    pair.host->sendReliable(2, ReliableChannel::Ordered, GameMessageType::Diagnostic,
                            large.data(), large.size());
    pair.pump(5000);
    REQUIRE(pair.clientObserver.reliable.size() >= 2);
    CHECK(pair.clientObserver.reliable.back().payload == large);
}

TEST_CASE(session_wrong_password_rejected) {
    SessionConfig hostConfig = hostConfigDefaults();
    hostConfig.password = "correct";
    SessionConfig clientConfig = clientConfigDefaults();
    clientConfig.password = "incorrect";
    PairFixture pair(hostConfig, clientConfig, 11);
    pair.start();
    pair.pump(1200);
    CHECK(pair.client->state() == SessionState::Rejected);
    REQUIRE_EQ(pair.clientObserver.rejects.size(), static_cast<size_t>(1));
    CHECK(pair.clientObserver.rejects.front().reason == RejectReason::BadPassword);
    CHECK(pair.host->activePlayerIds().empty());
    CHECK_EQ(pair.host->statistics().authFailures, static_cast<uint64_t>(1));
    CHECK_EQ(pair.host->statistics().handshakesRejected, static_cast<uint64_t>(1));
}

TEST_CASE(session_unauthorized_packets_are_dropped) {
    SessionConfig hostConfig = hostConfigDefaults();
    SessionConfig clientConfig = clientConfigDefaults();
    PairFixture pair(hostConfig, clientConfig, 13);
    pair.start();
    pair.pump(1000);
    REQUIRE(pair.client->state() == SessionState::Connected);
    const uint64_t failuresBefore = pair.host->statistics().authFailures;

    PacketHeader wrongSession;
    wrongSession.type = PacketType::Ack;
    wrongSession.sessionId = pair.host->sessionId() + 1;
    wrongSession.version = static_cast<uint16_t>(kProtocolVersion);
    std::vector<uint8_t> encoded;
    REQUIRE(encodePacket(wrongSession, nullptr, 0, encoded));
    pair.clientTransport->send(pair.hostNode, encoded.data(), encoded.size(), pair.now);
    pair.pump(200);
    CHECK(pair.host->statistics().authFailures >= failuresBefore + 1);

    PacketHeader zeroToken;
    zeroToken.type = PacketType::Ack;
    zeroToken.sessionId = pair.host->sessionId();
    zeroToken.version = static_cast<uint16_t>(kProtocolVersion);
    zeroToken.token = {};
    REQUIRE(encodePacket(zeroToken, nullptr, 0, encoded));
    pair.clientTransport->send(pair.hostNode, encoded.data(), encoded.size(), pair.now);
    pair.pump(200);
    CHECK(pair.host->statistics().authFailures >= failuresBefore + 2);
    CHECK(pair.client->state() == SessionState::Connected);
}

TEST_CASE(session_protocol_version_mismatch_rejected) {
    VirtualNetwork network(17);
    const EndpointId hostNode = network.addNode();
    const EndpointId clientNode = network.addNode();
    auto hostTransport = network.makeTransport(hostNode);
    auto clientTransport = network.makeTransport(clientNode);
    SessionConfig hostConfig = hostConfigDefaults();
    HostSession host(*hostTransport, hostConfig, nullptr);
    host.start(0);

    bool received = false;
    std::vector<uint8_t> receivedBytes;
    clientTransport->setReceiveCallback([&](EndpointId, const uint8_t* data, size_t length,
                                             Millis) {
        received = true;
        receivedBytes.assign(data, data + length);
    });
    REQUIRE(clientTransport->start(0));
    const EndpointId destination =
        clientTransport->resolve(std::to_string(hostNode), 7777, 0);
    REQUIRE(destination != kInvalidEndpoint);

    PacketHeader hello;
    hello.type = PacketType::Hello;
    hello.version = static_cast<uint16_t>(kProtocolVersion + 1);
    std::vector<uint8_t> payload(64, 0);
    Writer writer(payload.data(), payload.size());
    writer.writeU64(0x123456789ABCDEF0ull);
    writer.writeString("OldClient", 32);
    payload.resize(writer.size());
    std::vector<uint8_t> encoded;
    REQUIRE(encodePacket(hello, payload.data(), payload.size(), encoded));
    REQUIRE(clientTransport->send(destination, encoded.data(), encoded.size(), 0));

    Millis now = 0;
    for (int i = 0; i < 100 && !received; ++i) {
        hostTransport->update(now);
        clientTransport->update(now);
        host.update(now);
        now += 16;
    }
    REQUIRE(received);
    PacketHeader replyHeader;
    const uint8_t* replyPayload = nullptr;
    size_t replyLength = 0;
    REQUIRE(decodePacket(receivedBytes.data(), receivedBytes.size(), replyHeader, replyPayload,
                         replyLength));
    CHECK(replyHeader.type == PacketType::Reject);
    std::string message;
    RejectReason reason = RejectReason::None;
    REQUIRE(replyLength >= 2);
    Reader reader(replyPayload, replyLength);
    uint8_t rawReason = 0;
    REQUIRE(reader.readU8(rawReason));
    REQUIRE(reader.readString(message, 64));
    reason = static_cast<RejectReason>(rawReason);
    CHECK(reason == RejectReason::VersionMismatch);
    CHECK_EQ(host.statistics().handshakesRejected, static_cast<uint64_t>(1));
}

TEST_CASE(session_full_rejects_second_client) {
    VirtualNetwork network(19);
    const EndpointId hostNode = network.addNode();
    const EndpointId client1Node = network.addNode();
    const EndpointId client2Node = network.addNode();
    auto hostTransport = network.makeTransport(hostNode);
    auto client1Transport = network.makeTransport(client1Node);
    auto client2Transport = network.makeTransport(client2Node);
    RecordingObserver hostObserver;
    RecordingObserver client1Observer;
    RecordingObserver client2Observer;
    SessionConfig hostConfig = hostConfigDefaults();
    hostConfig.maxPlayers = 2;
    SessionConfig clientConfig = clientConfigDefaults();
    HostSession host(*hostTransport, hostConfig, &hostObserver);
    ClientSession client1(*client1Transport, clientConfig, &client1Observer);
    ClientSession client2(*client2Transport, clientConfig, &client2Observer);
    host.start(0);
    client1.start(hostNode, 0);
    client2.start(hostNode, 0);

    Millis now = 0;
    for (int i = 0; i < 150; ++i) {
        hostTransport->update(now);
        client1Transport->update(now);
        client2Transport->update(now);
        host.update(now);
        client1.update(now);
        client2.update(now);
        now += 16;
    }
    const bool c1Connected = client1.state() == SessionState::Connected;
    const bool c2Connected = client2.state() == SessionState::Connected;
    const bool c1Rejected = client1.state() == SessionState::Rejected;
    const bool c2Rejected = client2.state() == SessionState::Rejected;
    CHECK(c1Connected || c2Connected);
    CHECK(c1Rejected || c2Rejected);
    CHECK_EQ(static_cast<int>(c1Connected) + static_cast<int>(c2Connected), 1);
    CHECK_EQ(host.activePlayerIds().size(), static_cast<size_t>(1));
    CHECK(host.statistics().handshakesRejected >= 1);
}

TEST_CASE(session_reconnects_after_timeout_with_resume) {
    SessionConfig hostConfig = hostConfigDefaults();
    SessionConfig clientConfig = clientConfigDefaults();
    PairFixture pair(hostConfig, clientConfig, 23);
    pair.start();
    pair.pump(1000);
    REQUIRE(pair.client->state() == SessionState::Connected);

    pair.network.cutLink(pair.hostNode, pair.clientNode, true);
    pair.pump(1600);
    CHECK(pair.client->state() == SessionState::Reconnecting);
    CHECK(pair.host->statistics().peerTimeouts >= 1);
    CHECK(!pair.host->peers().empty());
    CHECK(!pair.host->peers().front().connected);

    pair.network.cutLink(pair.hostNode, pair.clientNode, false);
    pair.pump(2500);
    CHECK(pair.client->state() == SessionState::Connected);
    REQUIRE_EQ(pair.host->activePlayerIds().size(), static_cast<size_t>(1));
    CHECK_EQ(pair.host->activePlayerIds().front(), static_cast<PlayerId>(2));
    CHECK(pair.host->statistics().resumptions >= 1);
    REQUIRE(!pair.hostObserver.peersConnected.empty());
    CHECK(pair.hostObserver.peersConnected.back().resumed);
    CHECK_EQ(pair.client->localPlayerId(), static_cast<PlayerId>(2));
}
