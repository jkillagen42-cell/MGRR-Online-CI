#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mgrr/online/mock_game.hpp"
#include "mgrr/online/session.hpp"
#include "mgrr/online/transport.hpp"

namespace mgrr::online {

struct SimulationConfig {
    uint64_t seed = 1;
    uint8_t maxPlayers = 2;
    uint8_t clientCount = 1;
    std::string password;
    VirtualNetworkConditions network{};
    uint32_t handshakeTimeoutMs = 3000;
    uint32_t connectionTimeoutMs = 1200;
    uint32_t reconnectGraceMs = 6000;
    uint32_t reconnectTimeoutMs = 5000;
    uint32_t pingIntervalMs = 250;
    bool autoReconnect = true;
};

class Simulation {
public:
    explicit Simulation(SimulationConfig config);
    ~Simulation();

    void start();
    void stop();
    void step();
    void runTicks(size_t ticks);
    void runForMs(Millis durationMs);

    bool waitForConnections(Millis timeoutMs);
    bool runUntilMissionComplete(Millis timeoutMs);

    void setAutoPlay(bool enabled) { autoPlay_ = enabled; }
    bool autoPlay() const { return autoPlay_; }

    void setClientLinkConnected(size_t clientIndex, bool connected);
    void setHostOnline(bool online);
    void setClientOnline(size_t clientIndex, bool online);
    void setNetworkConditions(const VirtualNetworkConditions& conditions);

    HostSession& hostSession() { return *hostSession_; }
    const HostSession& hostSession() const { return *hostSession_; }
    MockGameServer& hostGame() { return *hostGame_; }
    const MockGameServer& hostGame() const { return *hostGame_; }
    ClientSession& clientSession(size_t index) { return *clientSessions_.at(index); }
    const ClientSession& clientSession(size_t index) const { return *clientSessions_.at(index); }
    MockGameClient& clientGame(size_t index) { return *clientGames_.at(index); }
    const MockGameClient& clientGame(size_t index) const { return *clientGames_.at(index); }

    size_t clientCount() const { return clientSessions_.size(); }
    Tick currentTick() const { return currentTick_; }
    Millis nowMs() const;
    bool allClientsConnected() const;
    std::string statusLine() const;
    size_t networkDeliveredPackets() const { return network_.deliveredPackets(); }
    size_t networkDroppedPackets() const { return network_.droppedPackets(); }
    size_t networkDuplicatedPackets() const { return network_.duplicatedPackets(); }
    size_t networkPendingEvents() const { return network_.pendingEvents(); }
    size_t networkQueueOverflowDrops() const { return network_.queueOverflowDrops(); }

private:
    void applyAutoPlay(Millis nowMs);
    void submitAssistForPlayer(bool isHost, size_t clientIndex, PlayerId playerId,
                               const WorldSnapshot& snapshot, Millis nowMs);

    SimulationConfig config_;
    VirtualNetwork network_;
    EndpointId hostNode_ = kInvalidEndpoint;
    std::vector<EndpointId> clientNodes_;
    std::unique_ptr<ITransport> hostTransport_;
    std::vector<std::unique_ptr<ITransport>> clientTransports_;
    std::unique_ptr<HostSession> hostSession_;
    std::unique_ptr<MockGameServer> hostGame_;
    std::vector<std::unique_ptr<ClientSession>> clientSessions_;
    std::vector<std::unique_ptr<MockGameClient>> clientGames_;
    Tick currentTick_ = 0;
    bool started_ = false;
    bool autoPlay_ = false;
};

}  // namespace mgrr::online
