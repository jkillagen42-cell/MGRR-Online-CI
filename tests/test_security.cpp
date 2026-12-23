#include "test_harness.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "mgrr/online/game_state.hpp"
#include "mgrr/online/mock_game.hpp"
#include "mgrr/online/protocol.hpp"
#include "mgrr/online/session.hpp"
#include "mgrr/online/transport.hpp"

using namespace mgrr::online;

TEST_CASE(security_random_packets_do_not_break_host_parser) {
    VirtualNetwork network(0xBAD5EEDull);
    const EndpointId hostNode = network.addNode();
    const EndpointId clientNode = network.addNode();
    auto hostTransport = network.makeTransport(hostNode);
    auto clientTransport = network.makeTransport(clientNode);
    SessionConfig config;
    config.maxPlayers = 3;
    config.handshakeTimeoutMs = 2000;
    HostSession host(*hostTransport, config, nullptr);
    host.start(0);

    std::mt19937_64 rng(0x1234ABCDull);
    constexpr int kPackets = 5000;
    std::vector<uint8_t> bytes;
    for (int i = 0; i < kPackets; ++i) {
        const size_t length = 1 + (rng() % 1300);
        bytes.resize(length);
        for (uint8_t& byte : bytes) {
            byte = static_cast<uint8_t>(rng() & 0xFF);
        }
        const Millis now = static_cast<Millis>(i) * 16;
        clientTransport->send(hostNode, bytes.data(), bytes.size(), now);
        hostTransport->update(now);
        host.update(now);
    }
    CHECK_EQ(host.statistics().packetsReceived, static_cast<uint64_t>(kPackets));
    CHECK(host.statistics().malformedPackets > 4900);
    CHECK(host.statistics().packetsDecoded <= host.statistics().packetsReceived);
}

TEST_CASE(security_random_snapshot_decoder_is_bounded) {
    std::mt19937_64 rng(0xFEEDFACEull);
    WorldSnapshot baseline;
    baseline.tick = 44;
    baseline.playerCount = 1;
    baseline.players[0].playerId = 1;
    baseline.players[0].entityId = 1;
    baseline.players[0].position = {1.0f, 0.0f, 2.0f};
    baseline.players[0].health = 100;
    baseline.players[0].stateFlags = StateFlags::kAlive;
    baseline.mission.missionId = 1;
    baseline.mission.completed = 0;
    baseline.mission.timeScale = 1.0f;

    std::vector<uint8_t> bytes;
    for (int i = 0; i < 20000; ++i) {
        const size_t length = rng() % 512;
        bytes.resize(length);
        for (uint8_t& byte : bytes) {
            byte = static_cast<uint8_t>(rng() & 0xFF);
        }
        WorldSnapshot output;
        bool wasFull = false;
        const WorldSnapshot* base = (i % 2 == 0) ? &baseline : nullptr;
        (void)decodeSnapshot(bytes.data(), bytes.size(), base, output, wasFull);
    }

    std::vector<uint8_t> valid;
    REQUIRE(encodeSnapshot(baseline, nullptr, true, valid));
    for (int i = 0; i < 2000; ++i) {
        std::vector<uint8_t> mutated = valid;
        if (!mutated.empty()) {
            const size_t index = rng() % mutated.size();
            mutated[index] ^= static_cast<uint8_t>(1u << (rng() % 8));
        }
        if (rng() % 3 == 0 && !mutated.empty()) {
            mutated.resize(rng() % mutated.size());
        }
        WorldSnapshot output;
        bool wasFull = false;
        (void)decodeSnapshot(mutated.data(), mutated.size(), nullptr, output, wasFull);
    }
}

TEST_CASE(security_random_snapshot_chunks_are_bounded) {
    VirtualNetwork network(3);
    const EndpointId hostNode = network.addNode();
    const EndpointId clientNode = network.addNode();
    auto hostTransport = network.makeTransport(hostNode);
    auto clientTransport = network.makeTransport(clientNode);
    SessionConfig config;
    ClientSession session(*clientTransport, config, nullptr);
    MockGameClient game(session);

    std::mt19937_64 rng(0xC0FFEEull);
    std::vector<uint8_t> bytes;
    for (int i = 0; i < 5000; ++i) {
        const size_t length = rng() % 1600;
        bytes.resize(length);
        for (uint8_t& byte : bytes) {
            byte = static_cast<uint8_t>(rng() & 0xFF);
        }
        game.onSnapshot(bytes.data(), bytes.size());
    }
    CHECK(game.stats().malformedChunks > 4000);
    CHECK(game.stats().snapshotChunksReceived <= 1000);
}

TEST_CASE(security_handshake_flood_is_rate_limited) {
    VirtualNetwork network(99);
    const EndpointId hostNode = network.addNode();
    auto hostTransport = network.makeTransport(hostNode);
    SessionConfig config;
    config.maxPlayers = 2;
    config.handshakeTimeoutMs = 5000;
    HostSession host(*hostTransport, config, nullptr);
    host.start(0);

    for (uint64_t i = 0; i < 40; ++i) {
        const EndpointId sourceNode = network.addNode();
        auto sourceTransport = network.makeTransport(sourceNode);
        PacketHeader hello;
        hello.type = PacketType::Hello;
        hello.version = static_cast<uint16_t>(kProtocolVersion);
        std::vector<uint8_t> payload(64, 0);
        Writer writer(payload.data(), payload.size());
        writer.writeU64(1000 + i);
        writer.writeString("Flood" + std::to_string(i), 32);
        payload.resize(writer.size());
        std::vector<uint8_t> encoded;
        REQUIRE(encodePacket(hello, payload.data(), payload.size(), encoded));
        REQUIRE(sourceTransport->send(hostNode, encoded.data(), encoded.size(), static_cast<Millis>(i) * 16));
        hostTransport->update(static_cast<Millis>(i) * 16);
    }
    CHECK_EQ(host.statistics().packetsReceived, static_cast<uint64_t>(40));
    CHECK_EQ(host.statistics().packetsDecoded, static_cast<uint64_t>(40));
    CHECK(host.statistics().rateLimited >= 24);
    CHECK_EQ(host.statistics().handshakesAccepted, static_cast<uint64_t>(0));

    host.update(6000);
    CHECK_EQ(host.statistics().rateLimited, static_cast<uint64_t>(24));
}
