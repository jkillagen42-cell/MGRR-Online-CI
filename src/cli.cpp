#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "mgrr/online/game_state.hpp"
#include "mgrr/online/mock_game.hpp"
#include "mgrr/online/session.hpp"
#include "mgrr/online/simulation.hpp"
#include "mgrr/online/transport.hpp"

using namespace mgrr::online;

#ifndef MGRR_ONLINE_VERSION
#define MGRR_ONLINE_VERSION "0.1.0-dev"
#endif

namespace {

Millis steadyNowMs() {
    return static_cast<Millis>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

std::string stateName(SessionState state) {
    switch (state) {
        case SessionState::Disconnected: return "disconnected";
        case SessionState::Handshaking: return "handshaking";
        case SessionState::Connected: return "connected";
        case SessionState::Reconnecting: return "reconnecting";
        case SessionState::TimedOut: return "timed_out";
        case SessionState::Rejected: return "rejected";
        case SessionState::HostLost: return "host_lost";
    }
    return "unknown";
}

void printUsage() {
    std::cout
        << "MGRR-Online diagnostic CLI\n\n"
        << "Commands:\n"
        << "  version  Print version and protocol information\n"
        << "  sim   Run a deterministic multi-instance mock multiplayer simulation\n"
        << "  host  Host a mock UDP session for LAN/Internet connectivity checks\n"
        << "  join  Join a mock UDP host for LAN/Internet connectivity checks\n\n"
        << "sim options:\n"
        << "  --clients N        Number of remote clients (0-3, default 1)\n"
        << "  --seconds N        Maximum simulated seconds (default 20)\n"
        << "  --seed N           Deterministic network seed (default 1)\n"
        << "  --latency-ms N     Base one-way latency (default 0)\n"
        << "  --jitter-ms N      Extra random latency (default 0)\n"
        << "  --loss P           Packet loss probability 0..1 (default 0)\n"
        << "  --duplicate P      Packet duplication probability 0..1 (default 0)\n"
        << "  --outage-ms N      Cut client 1 for N simulated ms and reconnect\n"
        << "  --password S       Session password (optional)\n"
        << "  --no-autoplay      Do not script movement/combat\n"
        << "  --verbose          Print periodic instance status\n"
        << "  --json             Print a machine-readable final summary\n\n"
        << "host/join options:\n"
        << "  --port N           UDP port (host default 7777; join default 7777)\n"
        << "  --host ADDRESS     Host address for join (default 127.0.0.1)\n"
        << "  --seconds N        Runtime in seconds (default 30)\n"
        << "  --name S           Player name\n"
        << "  --password S       Session password (optional)\n"
        << "  --max-players N    Total players including host (default 2)\n"
        << "  --no-mission       Only run handshake, ping and session diagnostics\n"
        << "  --quiet            Suppress periodic status lines\n";
}

class Options {
public:
    Options(int argc, char** argv, int startIndex) {
        for (int i = startIndex; i < argc; ++i) {
            std::string token = argv[i];
            if (token.rfind("--", 0) != 0) {
                positional_.push_back(token);
                continue;
            }
            token.erase(0, 2);
            if (i + 1 < argc) {
                std::string next = argv[i + 1];
                if (next.rfind("--", 0) != 0) {
                    values_[token] = next;
                    ++i;
                    continue;
                }
            }
            flags_[token] = true;
        }
    }

    bool has(const std::string& name) const { return values_.count(name) != 0; }
    bool flag(const std::string& name) const { return flags_.count(name) != 0; }
    const std::vector<std::string>& positional() const { return positional_; }

    std::string stringValue(const std::string& name, const std::string& fallback = {}) const {
        const auto it = values_.find(name);
        return it == values_.end() ? fallback : it->second;
    }

    uint64_t u64Value(const std::string& name, uint64_t fallback) const {
        const auto it = values_.find(name);
        if (it == values_.end()) return fallback;
        try {
            return static_cast<uint64_t>(std::stoull(it->second));
        } catch (...) {
            return fallback;
        }
    }

    uint16_t u16Value(const std::string& name, uint16_t fallback) const {
        return static_cast<uint16_t>(std::min<uint64_t>(u64Value(name, fallback), 65535u));
    }

    double doubleValue(const std::string& name, double fallback) const {
        const auto it = values_.find(name);
        if (it == values_.end()) return fallback;
        try {
            return std::stod(it->second);
        } catch (...) {
            return fallback;
        }
    }

private:
    std::map<std::string, std::string> values_;
    std::map<std::string, bool> flags_;
    std::vector<std::string> positional_;
};

int runSimulation(const Options& options) {
    SimulationConfig config;
    config.seed = options.u64Value("seed", 1);
    const uint64_t requestedClients = options.u64Value("clients", 1);
    config.clientCount =
        static_cast<uint8_t>(std::min<uint64_t>(requestedClients, kMaxPlayers - 1));
    config.maxPlayers = static_cast<uint8_t>(config.clientCount + 1);
    config.password = options.stringValue("password");
    config.network.latencyMs =
        static_cast<uint32_t>(options.u64Value("latency-ms", 0));
    config.network.jitterMs = static_cast<uint32_t>(options.u64Value("jitter-ms", 0));
    config.network.loss = std::clamp(options.doubleValue("loss", 0.0), 0.0, 1.0);
    config.network.duplication =
        std::clamp(options.doubleValue("duplicate", 0.0), 0.0, 1.0);
    const uint32_t worstLatency = config.network.latencyMs + config.network.jitterMs;
    config.handshakeTimeoutMs =
        std::max<uint32_t>(5000, worstLatency * 6u + 2000u);
    config.connectionTimeoutMs = std::max<uint32_t>(1200, worstLatency * 5u + 800u);
    config.reconnectGraceMs = 8000;
    config.reconnectTimeoutMs = 6000;
    config.pingIntervalMs = 250;
    config.autoReconnect = true;

    const uint64_t seconds = std::max<uint64_t>(1, options.u64Value("seconds", 20));
    const uint64_t outageMs = options.u64Value("outage-ms", 0);
    const bool autoPlay = !options.flag("no-autoplay");
    const bool verbose = options.flag("verbose");
    const bool json = options.flag("json");

    Simulation simulation(config);
    simulation.start();
    const bool connected = simulation.waitForConnections(20000);
    if (!connected) {
        std::cout << "Simulation failed to connect all clients.\n";
        std::cout << simulation.statusLine() << "\n";
        return 2;
    }

    simulation.hostGame().startMission(simulation.nowMs());
    simulation.setAutoPlay(autoPlay);

    bool reconnected = true;
    bool didOutage = false;
    if (outageMs > 0 && simulation.clientCount() > 0) {
        didOutage = true;
        simulation.runTicks(20);
        simulation.setClientLinkConnected(0, false);
        if (verbose) {
            std::cout << "Cut client link for " << outageMs << " simulated ms.\n";
        }
        simulation.runForMs(outageMs);
        simulation.setClientLinkConnected(0, true);
        reconnected = simulation.waitForConnections(20000);
        if (verbose) {
            std::cout << "Client link restored; reconnected=" << (reconnected ? "true" : "false")
                      << "\n";
        }
    }

    const Millis startTime = simulation.nowMs();
    Millis lastPrint = startTime;
    while (simulation.nowMs() < startTime + seconds * 1000ull) {
        simulation.step();
        if (verbose && simulation.nowMs() >= lastPrint + 1000ull) {
            std::cout << simulation.statusLine() << "\n";
            lastPrint = simulation.nowMs();
        }
        if (simulation.hostGame().missionCompleted()) {
            break;
        }
    }

    const bool completed = simulation.hostGame().missionCompleted();
    if (json) {
        std::cout << "{\n"
                  << "  \"mode\": \"simulation\",\n"
                  << "  \"seed\": " << config.seed << ",\n"
                  << "  \"clients\": " << static_cast<int>(config.clientCount) << ",\n"
                  << "  \"socket_free\": true,\n"
                  << "  \"ticks\": " << simulation.currentTick() << ",\n"
                  << "  \"simulated_ms\": " << simulation.nowMs() << ",\n"
                  << "  \"connected\": " << (connected ? "true" : "false") << ",\n"
                  << "  \"did_outage\": " << (didOutage ? "true" : "false") << ",\n"
                  << "  \"reconnected\": " << (reconnected ? "true" : "false") << ",\n"
                  << "  \"mission_started\": " << (simulation.hostGame().missionStarted() ? "true" : "false") << ",\n"
                  << "  \"mission_completed\": " << (completed ? "true" : "false") << ",\n"
                  << "  \"boss_phase\": " << simulation.hostGame().bossPhase() << ",\n"
                  << "  \"enemies_remaining\": " << simulation.hostGame().enemyCount() << ",\n"
                  << "  \"server\": {\n"
                  << "    \"snapshots_sent\": " << simulation.hostGame().stats().snapshotsSent << ",\n"
                  << "    \"full_snapshots_sent\": " << simulation.hostGame().stats().fullSnapshotsSent << ",\n"
                  << "    \"delta_snapshots_sent\": " << simulation.hostGame().stats().deltaSnapshotsSent << ",\n"
                  << "    \"snapshot_chunks_sent\": " << simulation.hostGame().stats().snapshotChunksSent << ",\n"
                  << "    \"enemies_spawned\": " << simulation.hostGame().stats().enemiesSpawned << ",\n"
                  << "    \"enemies_destroyed\": " << simulation.hostGame().stats().enemiesDestroyed << ",\n"
                  << "    \"damage_events\": " << simulation.hostGame().stats().damageEvents << ",\n"
                  << "    \"player_deaths\": " << simulation.hostGame().stats().playerDeaths << ",\n"
                  << "    \"player_respawns\": " << simulation.hostGame().stats().playerRespawns << ",\n"
                  << "    \"boss_phase_transitions\": " << simulation.hostGame().stats().bossPhaseTransitions << ",\n"
                  << "    \"mission_completions\": " << simulation.hostGame().stats().missionCompletions << "\n"
                  << "  },\n"
                  << "  \"network\": {\n"
                  << "    \"delivered_packets\": " << simulation.networkDeliveredPackets() << ",\n"
                  << "    \"dropped_packets\": " << simulation.networkDroppedPackets() << ",\n"
                  << "    \"duplicated_packets\": " << simulation.networkDuplicatedPackets() << ",\n"
                  << "    \"queue_overflow_drops\": " << simulation.networkQueueOverflowDrops() << "\n"
                  << "  },\n"
                  << "  \"clients_detail\": [";
        for (size_t i = 0; i < simulation.clientCount(); ++i) {
            if (i != 0) std::cout << ", ";
            std::cout << "{\"index\": " << (i + 1)
                      << ", \"state\": \"" << stateName(simulation.clientSession(i).state()) << "\""
                      << ", \"snapshots_applied\": " << simulation.clientGame(i).stats().snapshotsApplied
                      << ", \"full_snapshot_requests\": " << simulation.clientGame(i).stats().fullSnapshotRequests
                      << ", \"rtt_ms\": " << simulation.clientSession(i).rttMs() << "}";
        }
        std::cout << "]\n}\n";
    } else {
        std::cout << "Simulation summary: " << simulation.statusLine() << "\n";
        std::cout << "mission_completed=" << (completed ? "true" : "false")
                  << " reconnected=" << (reconnected ? "true" : "false") << "\n";
    }

    if (!autoPlay) {
        return connected ? 0 : 2;
    }
    return completed ? 0 : 3;
}

int runHost(const Options& options) {
    const uint16_t port = options.u16Value("port", 7777);
    const uint64_t seconds = std::max<uint64_t>(1, options.u64Value("seconds", 30));
    const bool quiet = options.flag("quiet");
    const bool runMission = !options.flag("no-mission");

    UdpTransport transport;
    if (!transport.start(port)) {
        std::cout << "Host failed to start UDP socket: " << transport.lastError() << "\n";
        return 2;
    }

    SessionConfig config;
    config.playerName = options.stringValue("name", "Host");
    config.password = options.stringValue("password");
    config.hostName = "MGRR-Online Host";
    config.maxPlayers = static_cast<uint8_t>(
        std::clamp<uint64_t>(options.u64Value("max-players", 2), 1, kMaxPlayers));
    config.handshakeTimeoutMs = 10000;
    config.connectionTimeoutMs = 8000;
    config.reconnectGraceMs = 30000;
    config.pingIntervalMs = 1000;

    HostSession session(transport, config, nullptr);
    MockGameServer game(session);
    session.setObserver(&game);
    const Millis start = steadyNowMs();
    session.start(start);
    if (runMission) {
        game.startMission(start);
    }
    std::cout << "MGRR-Online mock host listening on UDP port " << transport.boundPort()
              << " (max players " << static_cast<int>(config.maxPlayers) << ")\n";
    std::cout << "Session ID: " << session.sessionId() << "\n";

    Millis lastPrint = start;
    while (steadyNowMs() < start + seconds * 1000ull) {
        const Millis now = steadyNowMs();
        transport.update(now);
        session.update(now);
        game.update(now);
        if (!quiet && now >= lastPrint + 1000ull) {
            const auto peers = session.peers();
            size_t connected = 0;
            for (const PeerInfo& peer : peers) {
                if (peer.connected) ++connected;
            }
            std::cout << "t=" << ((now - start) / 1000) << "s peers=" << connected
                      << "/" << static_cast<int>(config.maxPlayers - 1)
                      << " missionTick=" << game.serverTick()
                      << " enemies=" << game.enemyCount()
                      << " completed=" << (game.missionCompleted() ? 1 : 0)
                      << " snapshots=" << game.stats().snapshotsSent << "\n";
            lastPrint = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    const auto peers = session.peers();
    size_t connected = 0;
    for (const PeerInfo& peer : peers) {
        if (peer.connected) ++connected;
    }
    std::cout << "Host stopped: connected_peers=" << connected
              << " snapshots=" << game.stats().snapshotsSent;
    if (!quiet) {
        for (const PeerInfo& peer : peers) {
            std::cout << " player" << peer.playerId << "=" << peer.name
                      << (peer.connected ? "(connected)" : "(offline)")
                      << " rtt=" << peer.rttMs << "ms";
        }
    }
    std::cout << "\n";
    session.stop();
    transport.stop();
    return connected > 0 || !runMission ? 0 : 3;
}

int runJoin(const Options& options) {
    const std::string host = options.stringValue("host", "127.0.0.1");
    const uint16_t port = options.u16Value("port", 7777);
    const uint64_t seconds = std::max<uint64_t>(1, options.u64Value("seconds", 30));
    const bool quiet = options.flag("quiet");

    UdpTransport transport;
    if (!transport.start(0)) {
        std::cout << "Join failed to start UDP socket: " << transport.lastError() << "\n";
        return 2;
    }
    const Millis start = steadyNowMs();
    const EndpointId hostEndpoint = transport.resolve(host, port, start);
    if (hostEndpoint == kInvalidEndpoint) {
        std::cout << "Could not resolve host " << host << ":" << port << ": "
                  << transport.lastError() << "\n";
        transport.stop();
        return 2;
    }

    SessionConfig config;
    config.playerName = options.stringValue("name", "Client");
    config.password = options.stringValue("password");
    config.maxPlayers = static_cast<uint8_t>(
        std::clamp<uint64_t>(options.u64Value("max-players", 2), 1, kMaxPlayers));
    config.handshakeTimeoutMs = 10000;
    config.connectionTimeoutMs = 8000;
    config.reconnectGraceMs = 30000;
    config.reconnectTimeoutMs = 10000;
    config.pingIntervalMs = 1000;
    config.autoReconnect = true;

    ClientSession session(transport, config, nullptr);
    MockGameClient game(session);
    session.setObserver(&game);
    session.start(hostEndpoint, start);
    std::cout << "Joining " << host << ":" << port << " as " << config.playerName << "\n";

    Millis lastPrint = start;
    while (steadyNowMs() < start + seconds * 1000ull) {
        const Millis now = steadyNowMs();
        transport.update(now);
        session.update(now);
        game.update(now);
        if (session.state() == SessionState::Rejected) {
            break;
        }
        if (!quiet && now >= lastPrint + 1000ull) {
            std::cout << "t=" << ((now - start) / 1000)
                      << "s state=" << stateName(session.state());
            if (session.state() == SessionState::Connected) {
                std::cout << " player=" << session.localPlayerId()
                          << " snapshotTick=" << game.lastAppliedSnapshotTick()
                          << " playersVisible=" << static_cast<int>(game.authoritativeSnapshot().playerCount)
                          << " enemiesVisible=" << static_cast<int>(game.authoritativeSnapshot().enemyCount)
                          << " rtt=" << session.rttMs() << "ms";
            }
            std::cout << "\n";
            lastPrint = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    std::cout << "Join stopped: state=" << stateName(session.state())
              << " player=" << session.localPlayerId()
              << " snapshotTick=" << game.lastAppliedSnapshotTick()
              << " snapshotsApplied=" << game.stats().snapshotsApplied
              << " rtt=" << session.rttMs() << "ms\n";
    const SessionState finalState = session.state();
    session.stop();
    transport.stop();
    if (finalState == SessionState::Rejected || finalState == SessionState::TimedOut) {
        return 2;
    }
    return finalState == SessionState::Connected || finalState == SessionState::HostLost ? 0 : 3;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        printUsage();
        return 1;
    }
    const std::string command = argv[1];
    if (command == "--help" || command == "-h" || command == "help") {
        printUsage();
        return 0;
    }
    if (command == "version" || command == "--version") {
        std::cout << "MGRR-Online " << MGRR_ONLINE_VERSION
                  << " protocol=" << kProtocolVersion
                  << " max_datagram=" << kMaxDatagramBytes << "\n";
        return 0;
    }
    const Options options(argc, argv, 2);
    if (command == "sim") {
        return runSimulation(options);
    }
    if (command == "host") {
        return runHost(options);
    }
    if (command == "join") {
        return runJoin(options);
    }
    std::cout << "Unknown command: " << command << "\n\n";
    printUsage();
    return 1;
}
