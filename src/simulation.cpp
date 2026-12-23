#include "mgrr/online/simulation.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "mgrr/online/game_state.hpp"

namespace mgrr::online {
namespace {

constexpr uint32_t kAttackIntervalTicks = 21;

const PlayerState* findPlayer(const WorldSnapshot& snapshot, PlayerId playerId) {
    for (uint8_t i = 0; i < snapshot.playerCount; ++i) {
        if (snapshot.players[i].playerId == playerId) {
            return &snapshot.players[i];
        }
    }
    return nullptr;
}

const EnemyState* findNearestEnemy(const WorldSnapshot& snapshot, const Vec3& position,
                                   float& outDistance) {
    const EnemyState* best = nullptr;
    float bestDistance = 0.0f;
    for (uint8_t i = 0; i < snapshot.enemyCount; ++i) {
        const EnemyState& enemy = snapshot.enemies[i];
        if ((enemy.flags & EnemyFlags::kAlive) == 0) {
            continue;
        }
        const float dx = enemy.position.x - position.x;
        const float dz = enemy.position.z - position.z;
        const float distance = std::sqrt(dx * dx + dz * dz);
        if (best == nullptr || distance < bestDistance) {
            best = &enemy;
            bestDistance = distance;
        }
    }
    outDistance = bestDistance;
    return best;
}

}  // namespace

Simulation::Simulation(SimulationConfig config) : config_(std::move(config)), network_(config_.seed) {
    if (static_cast<size_t>(config_.clientCount) + 1 > kMaxPlayers) {
        config_.clientCount = static_cast<uint8_t>(kMaxPlayers - 1);
    }
    if (config_.maxPlayers < static_cast<uint8_t>(config_.clientCount + 1)) {
        config_.maxPlayers = static_cast<uint8_t>(config_.clientCount + 1);
    }
    config_.maxPlayers = static_cast<uint8_t>(
        std::clamp<int>(config_.maxPlayers, 1, static_cast<int>(kMaxPlayers)));
    config_.connectionTimeoutMs = std::max<uint32_t>(config_.connectionTimeoutMs, 100);
    config_.handshakeTimeoutMs = std::max<uint32_t>(config_.handshakeTimeoutMs, 100);
    config_.pingIntervalMs = std::max<uint32_t>(config_.pingIntervalMs, 50);
    network_.setConditions(config_.network);

    hostNode_ = network_.addNode();
    for (size_t i = 0; i < config_.clientCount; ++i) {
        clientNodes_.push_back(network_.addNode());
    }

    hostTransport_ = network_.makeTransport(hostNode_);
    SessionConfig hostConfig;
    hostConfig.playerName = "Host";
    hostConfig.password = config_.password;
    hostConfig.hostName = "MGRR-Online Host";
    hostConfig.maxPlayers = config_.maxPlayers;
    hostConfig.handshakeTimeoutMs = config_.handshakeTimeoutMs;
    hostConfig.connectionTimeoutMs = config_.connectionTimeoutMs;
    hostConfig.reconnectGraceMs = config_.reconnectGraceMs;
    hostConfig.reconnectTimeoutMs = config_.reconnectTimeoutMs;
    hostConfig.pingIntervalMs = config_.pingIntervalMs;
    hostSession_ = std::make_unique<HostSession>(*hostTransport_, hostConfig, nullptr);
    hostGame_ = std::make_unique<MockGameServer>(*hostSession_);
    hostSession_->setObserver(hostGame_.get());

    for (size_t i = 0; i < config_.clientCount; ++i) {
        clientTransports_.push_back(network_.makeTransport(clientNodes_[i]));
        SessionConfig clientConfig;
        clientConfig.playerName = "Client " + std::to_string(i + 1);
        clientConfig.password = config_.password;
        clientConfig.maxPlayers = config_.maxPlayers;
        clientConfig.handshakeTimeoutMs = config_.handshakeTimeoutMs;
        clientConfig.connectionTimeoutMs = config_.connectionTimeoutMs;
        clientConfig.reconnectGraceMs = config_.reconnectGraceMs;
        clientConfig.reconnectTimeoutMs = config_.reconnectTimeoutMs;
        clientConfig.pingIntervalMs = config_.pingIntervalMs;
        clientConfig.autoReconnect = config_.autoReconnect;
        clientSessions_.push_back(
            std::make_unique<ClientSession>(*clientTransports_.back(), clientConfig, nullptr));
        clientGames_.push_back(std::make_unique<MockGameClient>(*clientSessions_.back()));
        clientSessions_.back()->setObserver(clientGames_.back().get());
    }
}

Simulation::~Simulation() { stop(); }

Millis Simulation::nowMs() const {
    return static_cast<Millis>(currentTick_) * 1000ull / 60ull;
}

void Simulation::start() {
    if (started_) {
        return;
    }
    started_ = true;
    const Millis now = nowMs();
    hostSession_->start(now);
    for (auto& session : clientSessions_) {
        session->start(hostNode_, now);
    }
}

void Simulation::stop() {
    if (!started_) {
        return;
    }
    for (auto& session : clientSessions_) {
        session->stop();
    }
    hostSession_->stop();
    started_ = false;
}

void Simulation::applyAutoPlay(Millis nowMs) {
    if (!hostGame_->missionStarted()) {
        return;
    }
    const WorldSnapshot hostSnapshot = hostGame_->snapshot();
    submitAssistForPlayer(true, 0, 1, hostSnapshot, nowMs);
    if (hostSnapshot.mission.completed != 0) {
        return;
    }
    for (size_t i = 0; i < clientSessions_.size(); ++i) {
        if (clientSessions_[i]->state() != SessionState::Connected ||
            !clientGames_[i]->hasAuthoritativeSnapshot()) {
            continue;
        }
        const PlayerId playerId = clientGames_[i]->localPlayerId();
        if (playerId == kInvalidPlayer) {
            continue;
        }
        submitAssistForPlayer(false, i, playerId, clientGames_[i]->authoritativeSnapshot(), nowMs);
    }
}

void Simulation::submitAssistForPlayer(bool isHost, size_t clientIndex, PlayerId playerId,
                                       const WorldSnapshot& snapshot, Millis nowMs) {
    const PlayerState* local = findPlayer(snapshot, playerId);
    if (local == nullptr) {
        return;
    }
    InputCommand command{};
    if ((local->stateFlags & StateFlags::kAlive) == 0 ||
        snapshot.mission.completed != 0) {
        if (isHost) {
            hostGame_->submitLocalInput(command);
        } else {
            clientGames_.at(clientIndex)->submitInput(command, nowMs);
        }
        return;
    }

    float distance = 0.0f;
    const EnemyState* enemy = findNearestEnemy(snapshot, local->position, distance);
    bool shouldAttack = false;
    ActionType action = ActionType::Attack;
    if (enemy != nullptr) {
        const float dx = enemy->position.x - local->position.x;
        const float dz = enemy->position.z - local->position.z;
        if (distance > 0.001f) {
            const float nx = dx / distance;
            const float nz = dz / distance;
            if (distance > 2.7f) {
                command.moveX = static_cast<int16_t>(std::clamp(nx * 32767.0f, -32767.0f, 32767.0f));
                command.moveY = static_cast<int16_t>(std::clamp(nz * 32767.0f, -32767.0f, 32767.0f));
            }
        }
        if (local->health < 45 && distance < 4.0f) {
            command.buttons |= kButtonBlock;
        }
        const uint32_t slot = (currentTick_ + playerId * 7u) % kAttackIntervalTicks;
        if (slot == 0 && distance <= 4.0f) {
            shouldAttack = true;
            if (((currentTick_ / kAttackIntervalTicks) % 5u) == 4u) {
                action = ActionType::HeavyAttack;
            }
        }
    }

    if (isHost) {
        hostGame_->submitLocalInput(command);
        if (shouldAttack) {
            hostGame_->submitLocalAction(action);
        }
    } else {
        MockGameClient& client = *clientGames_.at(clientIndex);
        client.submitInput(command, nowMs);
        if (shouldAttack) {
            client.submitAction(action, nowMs);
        }
    }
}

void Simulation::step() {
    if (!started_) {
        return;
    }
    const Millis now = nowMs();
    if (autoPlay_) {
        applyAutoPlay(now);
    }

    hostTransport_->update(now);
    for (auto& transport : clientTransports_) {
        transport->update(now);
    }
    hostSession_->update(now);
    for (size_t i = 0; i < clientSessions_.size(); ++i) {
        clientSessions_[i]->update(now);
        clientGames_[i]->update(now);
    }
    hostGame_->update(now);
    ++currentTick_;
}

void Simulation::runTicks(size_t ticks) {
    for (size_t i = 0; i < ticks; ++i) {
        step();
    }
}

void Simulation::runForMs(Millis durationMs) {
    const Millis startTime = nowMs();
    while (nowMs() < startTime + durationMs) {
        step();
    }
}

bool Simulation::allClientsConnected() const {
    for (const auto& session : clientSessions_) {
        if (session->state() != SessionState::Connected) {
            return false;
        }
    }
    return true;
}

bool Simulation::waitForConnections(Millis timeoutMs) {
    if (!started_) {
        start();
    }
    const Millis startTime = nowMs();
    while (nowMs() < startTime + timeoutMs) {
        step();
        bool allConnected = true;
        for (const auto& session : clientSessions_) {
            const SessionState state = session->state();
            if (state == SessionState::Rejected || state == SessionState::TimedOut ||
                state == SessionState::HostLost) {
                return false;
            }
            if (state != SessionState::Connected) {
                allConnected = false;
            }
        }
        if (allConnected) {
            return true;
        }
    }
    return false;
}

bool Simulation::runUntilMissionComplete(Millis timeoutMs) {
    if (!started_) {
        start();
    }
    const Millis startTime = nowMs();
    while (nowMs() < startTime + timeoutMs) {
        step();
        if (hostGame_->missionCompleted()) {
            return true;
        }
    }
    return hostGame_->missionCompleted();
}

void Simulation::setClientLinkConnected(size_t clientIndex, bool connected) {
    if (clientIndex >= clientNodes_.size()) {
        return;
    }
    network_.cutLink(hostNode_, clientNodes_[clientIndex], !connected);
}

void Simulation::setHostOnline(bool online) { network_.setOnline(hostNode_, online); }

void Simulation::setClientOnline(size_t clientIndex, bool online) {
    if (clientIndex < clientNodes_.size()) {
        network_.setOnline(clientNodes_[clientIndex], online);
    }
}

void Simulation::setNetworkConditions(const VirtualNetworkConditions& conditions) {
    network_.setConditions(conditions);
}

std::string Simulation::statusLine() const {
    std::ostringstream stream;
    stream << "tick=" << currentTick_ << " nowMs=" << nowMs()
           << " missionStarted=" << (hostGame_->missionStarted() ? 1 : 0)
           << " completed=" << (hostGame_->missionCompleted() ? 1 : 0)
           << " bossPhase=" << hostGame_->bossPhase()
           << " enemies=" << hostGame_->enemyCount();
    const WorldSnapshot hostSnapshot = hostGame_->snapshot();
    stream << " players=" << static_cast<int>(hostSnapshot.playerCount)
           << " hostSnapshots=" << hostGame_->stats().snapshotsSent;
    for (size_t i = 0; i < clientSessions_.size(); ++i) {
        stream << " client" << (i + 1) << "="
               << static_cast<int>(clientSessions_[i]->state())
               << " applied=" << clientGames_[i]->lastAppliedSnapshotTick()
               << " rtt=" << clientSessions_[i]->rttMs();
    }
    stream << " delivered=" << network_.deliveredPackets()
           << " dropped=" << network_.droppedPackets()
           << " queued=" << network_.pendingEvents();
    return stream.str();
}

}  // namespace mgrr::online
