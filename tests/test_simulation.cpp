#include "test_harness.hpp"

#include <cmath>
#include <cstdint>

#include "mgrr/online/game_state.hpp"
#include "mgrr/online/mock_game.hpp"
#include "mgrr/online/simulation.hpp"

using namespace mgrr::online;

namespace {

const PlayerState* playerById(const WorldSnapshot& snapshot, PlayerId playerId) {
    for (uint8_t i = 0; i < snapshot.playerCount; ++i) {
        if (snapshot.players[i].playerId == playerId) {
            return &snapshot.players[i];
        }
    }
    return nullptr;
}

SimulationConfig fastConfig(uint64_t seed) {
    SimulationConfig config;
    config.seed = seed;
    config.clientCount = 1;
    config.maxPlayers = 2;
    config.handshakeTimeoutMs = 3000;
    config.connectionTimeoutMs = 1500;
    config.reconnectGraceMs = 6000;
    config.reconnectTimeoutMs = 5000;
    config.pingIntervalMs = 150;
    config.autoReconnect = true;
    return config;
}

}  // namespace

TEST_CASE(simulation_two_players_move_and_replicate) {
    Simulation simulation(fastConfig(31));
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(false);

    const WorldSnapshot spawnState = simulation.hostGame().snapshot();
    const PlayerState* hostSpawn = playerById(spawnState, 1);
    const PlayerState* clientSpawn = playerById(spawnState, 2);
    REQUIRE(hostSpawn != nullptr);
    REQUIRE(clientSpawn != nullptr);
    const float hostStartX = hostSpawn->position.x;
    const float clientStartX = clientSpawn->position.x;

    InputCommand move;
    move.moveX = 32767;
    for (int i = 0; i < 60; ++i) {
        simulation.hostGame().submitLocalInput(move);
        REQUIRE(simulation.clientGame(0).submitInput(move, simulation.nowMs()));
        simulation.step();
    }
    InputCommand stop;
    for (int i = 0; i < 12; ++i) {
        simulation.hostGame().submitLocalInput(stop);
        simulation.clientGame(0).submitInput(stop, simulation.nowMs());
        simulation.step();
    }

    const WorldSnapshot server = simulation.hostGame().snapshot();
    const PlayerState* hostPlayer = playerById(server, 1);
    const PlayerState* remotePlayer = playerById(server, 2);
    REQUIRE(hostPlayer != nullptr);
    REQUIRE(remotePlayer != nullptr);
    CHECK(hostPlayer->position.x > hostStartX + 4.0f);
    CHECK(remotePlayer->position.x > clientStartX + 4.0f);
    CHECK_EQ(simulation.clientSession(0).state(), SessionState::Connected);
    CHECK(simulation.clientGame(0).hasAuthoritativeSnapshot());
    const PlayerState* clientView = playerById(simulation.clientGame(0).authoritativeSnapshot(), 2);
    REQUIRE(clientView != nullptr);
    CHECK(clientView->position.x > clientStartX + 4.0f);
    CHECK(std::fabs(clientView->position.x - remotePlayer->position.x) < 1.5f);
    REQUIRE(simulation.clientGame(0).hasPrediction());
    CHECK(std::fabs(simulation.clientGame(0).predictedLocalPlayer().position.x -
                    remotePlayer->position.x) < 1.5f);
    CHECK_EQ(simulation.hostGame().stats().snapshotsSent > 0, true);
    CHECK_EQ(simulation.clientGame(0).stats().snapshotsApplied > 0, true);
}

TEST_CASE(simulation_autoplay_completes_mission_and_synchronizes_clients) {
    Simulation simulation(fastConfig(37));
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(true);
    REQUIRE(simulation.runUntilMissionComplete(60000));
    simulation.setAutoPlay(false);
    simulation.runForMs(1200);

    const MockGameStats& stats = simulation.hostGame().stats();
    CHECK(simulation.hostGame().missionCompleted());
    CHECK_EQ(stats.enemiesDestroyed >= 3, true);
    CHECK_EQ(stats.missionCompletions, static_cast<uint64_t>(1));
    CHECK_EQ(stats.bossPhaseTransitions >= 3, true);
    CHECK_EQ(stats.damageEvents > 0, true);
    CHECK_EQ(stats.fullSnapshotsSent > 0, true);
    CHECK_EQ(stats.deltaSnapshotsSent > 0, true);
    CHECK(simulation.clientGame(0).stats().snapshotsApplied > 0);
    CHECK(simulation.clientGame(0).hasAuthoritativeSnapshot());
    CHECK_EQ(simulation.clientGame(0).authoritativeSnapshot().mission.completed,
             static_cast<uint8_t>(1));
    CHECK_EQ(simulation.clientGame(0).authoritativeSnapshot().playerCount,
             static_cast<uint8_t>(2));
    CHECK_EQ(simulation.clientGame(0).authoritativeSnapshot().enemyCount,
             static_cast<uint8_t>(0));
    const WorldSnapshot finalWorld = simulation.hostGame().snapshot();
    const PlayerState* hostFinal = playerById(finalWorld, 1);
    const PlayerState* clientFinal = playerById(finalWorld, 2);
    REQUIRE(hostFinal != nullptr);
    REQUIRE(clientFinal != nullptr);
    CHECK(hostFinal->lastProcessedActionSequence > 0);
    CHECK(clientFinal->lastProcessedActionSequence > 0);
}

TEST_CASE(simulation_player_death_and_respawn_replicate) {
    Simulation simulation(fastConfig(41));
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(false);
    simulation.runForMs(36000);
    CHECK(simulation.hostGame().stats().playerDeaths >= 1);
    CHECK(simulation.hostGame().stats().playerRespawns >= 1);
    CHECK(simulation.hostGame().stats().snapshotsSent > 100);
    CHECK(simulation.clientGame(0).stats().snapshotsApplied > 100);
    CHECK_EQ(simulation.hostGame().snapshot().playerCount, static_cast<uint8_t>(2));
}

TEST_CASE(simulation_disconnect_resume_and_mission_completion) {
    SimulationConfig config = fastConfig(43);
    config.connectionTimeoutMs = 600;
    config.reconnectGraceMs = 6000;
    config.reconnectTimeoutMs = 5000;
    config.pingIntervalMs = 100;
    Simulation simulation(config);
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(true);
    simulation.runTicks(20);

    simulation.setClientLinkConnected(0, false);
    simulation.runForMs(1800);
    CHECK(simulation.clientSession(0).state() == SessionState::Reconnecting);
    CHECK(simulation.hostSession().statistics().peerTimeouts >= 1);

    simulation.setClientLinkConnected(0, true);
    REQUIRE(simulation.waitForConnections(6000));
    CHECK(simulation.clientSession(0).state() == SessionState::Connected);
    CHECK(simulation.hostSession().statistics().resumptions >= 1);
    CHECK_EQ(simulation.clientSession(0).localPlayerId(), static_cast<PlayerId>(2));
    simulation.runTicks(120);
    CHECK_EQ(simulation.hostGame().snapshot().playerCount, static_cast<uint8_t>(2));

    REQUIRE(simulation.runUntilMissionComplete(60000));
    simulation.setAutoPlay(false);
    simulation.runForMs(1000);
    CHECK(simulation.hostGame().missionCompleted());
    CHECK_EQ(simulation.clientGame(0).authoritativeSnapshot().mission.completed,
             static_cast<uint8_t>(1));
}

TEST_CASE(simulation_lossy_latency_fault_qualification) {
    SimulationConfig config = fastConfig(47);
    config.network.latencyMs = 100;
    config.network.jitterMs = 400;
    config.network.loss = 0.05;
    config.network.duplication = 0.02;
    config.handshakeTimeoutMs = 12000;
    config.connectionTimeoutMs = 3000;
    config.reconnectGraceMs = 10000;
    config.reconnectTimeoutMs = 8000;
    config.pingIntervalMs = 250;
    Simulation simulation(config);
    simulation.start();
    REQUIRE(simulation.waitForConnections(30000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(true);
    REQUIRE(simulation.runUntilMissionComplete(90000));
    simulation.setAutoPlay(false);
    simulation.runForMs(1500);

    CHECK(simulation.hostGame().missionCompleted());
    CHECK(simulation.clientGame(0).stats().snapshotsApplied > 0);
    CHECK(simulation.clientGame(0).stats().snapshotChunksReceived > 0);
    CHECK(simulation.hostGame().stats().fullSnapshotsSent > 0);
    CHECK(simulation.hostSession().statistics().peerTimeouts == 0);
    const auto peers = simulation.hostSession().peers();
    REQUIRE_EQ(peers.size(), static_cast<size_t>(1));
    CHECK(peers.front().connected);
    CHECK(peers.front().rttMs >= 150);
    CHECK(simulation.networkDroppedPackets() > 0);
    CHECK(simulation.networkDuplicatedPackets() > 0);
}

TEST_CASE(simulation_host_termination_is_detected_without_crash) {
    SimulationConfig config = fastConfig(53);
    config.connectionTimeoutMs = 600;
    config.reconnectTimeoutMs = 2500;
    config.reconnectGraceMs = 8000;
    config.pingIntervalMs = 100;
    Simulation simulation(config);
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(false);
    simulation.runForMs(500);
    REQUIRE(simulation.clientGame(0).hasAuthoritativeSnapshot());
    simulation.setHostOnline(false);
    simulation.runForMs(4000);
    CHECK(simulation.clientSession(0).state() == SessionState::HostLost);
    CHECK(simulation.clientGame(0).hasAuthoritativeSnapshot());
    simulation.setHostOnline(true);
    simulation.runTicks(20);
    CHECK(simulation.clientSession(0).state() == SessionState::HostLost);
}

TEST_CASE(simulation_client_expiry_removes_player_after_grace) {
    SimulationConfig config = fastConfig(61);
    config.connectionTimeoutMs = 400;
    config.reconnectGraceMs = 800;
    config.reconnectTimeoutMs = 1500;
    config.pingIntervalMs = 100;
    Simulation simulation(config);
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(false);
    simulation.runForMs(300);
    REQUIRE_EQ(simulation.hostGame().snapshot().playerCount, static_cast<uint8_t>(2));

    simulation.setClientLinkConnected(0, false);
    simulation.runForMs(2200);
    CHECK_EQ(simulation.hostGame().snapshot().playerCount, static_cast<uint8_t>(1));
    CHECK(simulation.hostSession().activePlayerIds().empty());
    CHECK(simulation.hostSession().peers().empty());
    CHECK(simulation.hostSession().statistics().peerTimeouts >= 1);
}

TEST_CASE(simulation_long_running_session_wraps_input_sequence) {
    SimulationConfig config = fastConfig(59);
    Simulation simulation(config);
    simulation.start();
    REQUIRE(simulation.waitForConnections(4000));
    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(true);
    REQUIRE(simulation.runUntilMissionComplete(60000));
    simulation.setAutoPlay(false);
    simulation.runForMs(500);

    InputCommand idle;
    for (int i = 0; i < 66000; ++i) {
        REQUIRE(simulation.clientGame(0).submitInput(idle, simulation.nowMs()));
        simulation.step();
    }
    simulation.runTicks(10);

    CHECK(simulation.clientSession(0).state() == SessionState::Connected);
    const uint16_t clientLast = simulation.clientGame(0).lastSentInputSequence();
    const WorldSnapshot server = simulation.hostGame().snapshot();
    const PlayerState* remote = playerById(server, 2);
    REQUIRE(remote != nullptr);
    CHECK_EQ(remote->lastProcessedInputSequence, clientLast);
    CHECK(simulation.clientGame(0).stats().inputsSent >= 66000);
    CHECK(simulation.clientGame(0).stats().snapshotsApplied > 1000);
}
