#include "mgrr/online/mock_game.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include "mgrr/online/protocol.hpp"
#include "mgrr/online/wire.hpp"

namespace mgrr::online {
namespace {

constexpr float kSimulationDt = 1.0f / 60.0f;
constexpr float kInitialBossPhaseThresholdHigh = 0.66f;
constexpr float kInitialBossPhaseThresholdLow = 0.33f;
constexpr uint32_t kHalfTurnBits = 0x80000000u;

bool sequenceGreater32(uint32_t a, uint32_t b) {
    return static_cast<int32_t>(a - b) > 0;
}

float distanceXZ(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

Vec3 directionXZ(const Vec3& from, const Vec3& to) {
    const float dx = to.x - from.x;
    const float dz = to.z - from.z;
    const float length = std::sqrt(dx * dx + dz * dz);
    if (length < 0.0001f) {
        return {};
    }
    return {dx / length, 0.0f, dz / length};
}

}  // namespace

MockGameServer::MockGameServer(HostSession& session) : session_(session) {
    mission_.missionId = 1;
    mission_.timeScale = 1.0f;
    players_[1].present = true;
    players_[1].active = true;
    resetPlayerSlot(1);
}

Vec3 MockGameServer::spawnPositionFor(PlayerId playerId) const {
    const float x = -8.0f + static_cast<float>(playerId > 0 ? playerId - 1 : 0) * 5.0f;
    return {std::clamp(x, -kArenaHalfExtent, kArenaHalfExtent), 0.0f, -10.0f};
}

void MockGameServer::resetPlayerSlot(PlayerId playerId) {
    if (playerId == 0 || playerId > kMaxPlayers) {
        return;
    }
    HostPlayer fresh;
    fresh.present = true;
    fresh.active = true;
    fresh.state.playerId = playerId;
    fresh.state.entityId = playerId;
    fresh.state.characterId = playerId > 0 ? playerId - 1 : 0;
    fresh.state.position = spawnPositionFor(playerId);
    fresh.state.yaw = 0.0f;
    fresh.state.health = kPlayerMaxHealth;
    fresh.state.animationState = 0;
    fresh.state.stateFlags = StateFlags::kAlive;
    fresh.state.lastProcessedInputSequence = 0;
    fresh.state.lastProcessedActionSequence = 0;
    fresh.state.respawnTimer = 0.0f;
    players_[playerId] = fresh;
}

void MockGameServer::startMission(Millis nowMs) {
    if (missionStarted_) {
        return;
    }
    missionStarted_ = true;
    serverTick_ = 0;
    nextEnemyEntityId_ = 100;
    nextSnapshotMs_ = nowMs;
    bladeModeTimer_ = 0.0f;
    mission_ = MissionState{};
    mission_.missionId = 1;
    mission_.timeScale = 1.0f;
    mission_.completed = 0;
    mission_.checkpoint = 0;
    mission_.objectiveMask = 0;
    mission_.bossPhase = 0;
    mission_.activeQte = 0;
    enemies_.clear();
    replication_.clear();
    for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
        if (players_[id].present) {
            players_[id].state.stateFlags &= ~StateFlags::kBladeMode;
            players_[id].state.lastProcessedInputSequence = players_[id].latestInput.sequence;
        }
    }
    spawnInitialWave();
}

void MockGameServer::spawnInitialWave() {
    if (enemies_.size() >= kMaxEnemies) {
        return;
    }
    spawnEnemy(kEnemyTypeGrunt, -4.0f, 8.0f, kEnemyHealth);
    spawnEnemy(kEnemyTypeGrunt, 4.0f, 8.0f, kEnemyHealth);
}

bool MockGameServer::spawnEnemy(uint32_t typeId, float x, float z, int32_t health) {
    if (enemies_.size() >= kMaxEnemies) {
        return false;
    }
    HostEnemy enemy;
    enemy.state.entityId = nextEnemyEntityId_++;
    enemy.state.typeId = typeId;
    enemy.state.position = {std::clamp(x, -kArenaHalfExtent, kArenaHalfExtent), 0.0f,
                            std::clamp(z, -kArenaHalfExtent, kArenaHalfExtent)};
    enemy.state.health = health;
    enemy.state.maxHealth = health;
    enemy.state.flags = EnemyFlags::kAlive;
    if (typeId == kBossType) {
        enemy.state.flags |= EnemyFlags::kBoss;
        enemy.state.aiState = 0;
    }
    enemies_.emplace(enemy.state.entityId, enemy);
    ++stats_.enemiesSpawned;
    return true;
}

void MockGameServer::spawnBoss() {
    if (spawnEnemy(kBossType, 0.0f, 5.0f, kBossHealth)) {
        mission_.bossPhase = 1;
        mission_.checkpoint = 1;
        ++stats_.bossPhaseTransitions;
    }
}

MockGameServer::HostPlayer* MockGameServer::findHostPlayer(PlayerId playerId) {
    if (playerId == 0 || playerId > kMaxPlayers) {
        return nullptr;
    }
    HostPlayer& player = players_[playerId];
    return player.present ? &player : nullptr;
}

MockGameServer::HostEnemy* MockGameServer::findNearestEnemy(const Vec3& position,
                                                            float maxDistance) {
    HostEnemy* best = nullptr;
    float bestDistance = maxDistance;
    for (auto& entry : enemies_) {
        if ((entry.second.state.flags & EnemyFlags::kAlive) == 0) {
            continue;
        }
        const float distance = distanceXZ(position, entry.second.state.position);
        if (distance <= bestDistance) {
            bestDistance = distance;
            best = &entry.second;
        }
    }
    return best;
}

PlayerId MockGameServer::findNearestAlivePlayer(const Vec3& position) const {
    PlayerId bestId = kInvalidPlayer;
    float bestDistance = std::numeric_limits<float>::max();
    for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
        const HostPlayer& player = players_[id];
        if (!player.present || !player.active ||
            (player.state.stateFlags & StateFlags::kAlive) == 0) {
            continue;
        }
        const float distance = distanceXZ(position, player.state.position);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestId = id;
        }
    }
    return bestId;
}

MockGameServer::HostEnemy* MockGameServer::findBoss() {
    for (auto& entry : enemies_) {
        if (entry.second.state.typeId == kBossType) {
            return &entry.second;
        }
    }
    return nullptr;
}

const MockGameServer::HostEnemy* MockGameServer::findBoss() const {
    for (const auto& entry : enemies_) {
        if (entry.second.state.typeId == kBossType) {
            return &entry.second;
        }
    }
    return nullptr;
}

void MockGameServer::applyDamageToPlayer(PlayerId playerId, int32_t damage) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr || !player->active ||
        (player->state.stateFlags & StateFlags::kAlive) == 0 || damage <= 0) {
        return;
    }
    if ((player->state.stateFlags & (StateFlags::kInvulnerable | StateFlags::kDodging)) != 0) {
        return;
    }
    int32_t applied = damage;
    if ((player->state.stateFlags & StateFlags::kBlocking) != 0) {
        applied = std::max(1, applied / 5);
    }
    player->state.health -= applied;
    ++stats_.damageEvents;
    if (player->state.health <= 0) {
        killPlayer(playerId);
    }
}

void MockGameServer::killPlayer(PlayerId playerId) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr || (player->state.stateFlags & StateFlags::kAlive) == 0) {
        return;
    }
    player->state.health = 0;
    player->state.stateFlags &=
        ~(StateFlags::kAlive | StateFlags::kAttacking | StateFlags::kBlocking |
          StateFlags::kDodging | StateFlags::kBladeMode | StateFlags::kMoving |
          StateFlags::kInvulnerable);
    player->state.stateFlags |= StateFlags::kRespawning;
    player->state.animationState = 6;
    player->state.velocity = {};
    player->respawnTimer = kRespawnDelaySeconds;
    player->state.respawnTimer = player->respawnTimer;
    player->attackCooldown = 0.0f;
    player->attackAnimationTimer = 0.0f;
    player->dodgeTimer = 0.0f;
    player->invulnerabilityTimer = 0.0f;
    ++stats_.playerDeaths;
}

void MockGameServer::respawnPlayer(PlayerId playerId) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr) {
        return;
    }
    player->state.health = kPlayerMaxHealth;
    player->state.position = spawnPositionFor(playerId);
    player->state.velocity = {};
    player->state.yaw = 0.0f;
    player->state.stateFlags = StateFlags::kAlive;
    player->state.animationState = 0;
    player->state.respawnTimer = 0.0f;
    player->attackCooldown = 0.0f;
    player->attackAnimationTimer = 0.0f;
    player->dodgeTimer = 0.0f;
    player->invulnerabilityTimer = 0.0f;
    player->respawnTimer = 0.0f;
    ++stats_.playerRespawns;
}

void MockGameServer::updatePlayer(PlayerId playerId, float dt) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr || !player->active) {
        return;
    }
    PlayerState& state = player->state;
    if ((state.stateFlags & StateFlags::kAlive) == 0) {
        if ((state.stateFlags & StateFlags::kRespawning) != 0) {
            player->respawnTimer = std::max(0.0f, player->respawnTimer - dt);
            state.respawnTimer = player->respawnTimer;
            if (player->respawnTimer <= 0.0f) {
                respawnPlayer(playerId);
            }
        }
        return;
    }

    player->attackCooldown = std::max(0.0f, player->attackCooldown - dt);
    if (player->attackAnimationTimer > 0.0f) {
        player->attackAnimationTimer = std::max(0.0f, player->attackAnimationTimer - dt);
        if (player->attackAnimationTimer <= 0.0f) {
            state.stateFlags &= ~StateFlags::kAttacking;
        }
    }
    if (player->dodgeTimer > 0.0f) {
        player->dodgeTimer = std::max(0.0f, player->dodgeTimer - dt);
        if (player->dodgeTimer <= 0.0f) {
            state.stateFlags &= ~StateFlags::kDodging;
        }
    }
    if (player->invulnerabilityTimer > 0.0f) {
        player->invulnerabilityTimer = std::max(0.0f, player->invulnerabilityTimer - dt);
    }
    if (player->invulnerabilityTimer <= 0.0f) {
        state.stateFlags &= ~StateFlags::kInvulnerable;
    }

    if ((player->latestInput.buttons & kButtonBlock) != 0) {
        state.stateFlags |= StateFlags::kBlocking;
    } else {
        state.stateFlags &= ~StateFlags::kBlocking;
    }

    applyPlayerMovement(state, player->latestInput, dt);
    state.lastProcessedInputSequence = player->latestInput.sequence;

    if ((state.stateFlags & StateFlags::kDodging) != 0) {
        state.animationState = 3;
    } else if ((state.stateFlags & StateFlags::kAttacking) != 0) {
        state.animationState = 2;
    } else if ((state.stateFlags & StateFlags::kBladeMode) != 0) {
        state.animationState = 5;
    } else if ((state.stateFlags & StateFlags::kBlocking) != 0) {
        state.animationState = 4;
    } else if ((state.stateFlags & StateFlags::kMoving) != 0) {
        state.animationState = 1;
    } else {
        state.animationState = 0;
    }
}

void MockGameServer::applyAction(PlayerId playerId, const ActionCommand& action) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr || !player->active) {
        return;
    }
    PlayerState& state = player->state;
    if (action.actionSequence == 0 ||
        !sequenceGreater32(action.actionSequence, state.lastProcessedActionSequence)) {
        return;
    }
    state.lastProcessedActionSequence = action.actionSequence;

    if ((state.stateFlags & StateFlags::kAlive) == 0) {
        if (action.type == ActionType::RespawnRequest && player->respawnTimer > 0.5f) {
            player->respawnTimer = 0.5f;
            state.respawnTimer = player->respawnTimer;
        }
        return;
    }

    switch (action.type) {
        case ActionType::Attack:
        case ActionType::HeavyAttack: {
            const bool heavy = action.type == ActionType::HeavyAttack;
            if (player->attackCooldown > 0.0f) {
                return;
            }
            player->attackCooldown = heavy ? 0.55f : 0.35f;
            player->attackAnimationTimer = heavy ? 0.35f : 0.25f;
            state.stateFlags |= StateFlags::kAttacking;
            state.animationState = 2;
            HostEnemy* enemy = findNearestEnemy(state.position, heavy ? 4.0f : 3.5f);
            if (enemy != nullptr) {
                const int32_t damage = heavy ? 45 : 25;
                enemy->state.health -= damage;
                ++stats_.damageEvents;
                if (enemy->state.health <= 0) {
                    destroyEnemy(enemy->state.entityId);
                } else {
                    updateBossPhase();
                }
            }
            break;
        }
        case ActionType::Dodge:
            player->invulnerabilityTimer = 0.4f;
            player->dodgeTimer = 0.25f;
            state.stateFlags |= StateFlags::kDodging | StateFlags::kInvulnerable;
            break;
        case ActionType::ToggleBladeMode:
            state.stateFlags ^= StateFlags::kBladeMode;
            if ((state.stateFlags & StateFlags::kBladeMode) != 0) {
                bladeModeTimer_ = 2.0f;
            }
            break;
        case ActionType::Interact:
            break;
        case ActionType::RespawnRequest:
            break;
        default:
            break;
    }
}

void MockGameServer::updateBladeMode(float dt) {
    if (bladeModeTimer_ > 0.0f) {
        bladeModeTimer_ = std::max(0.0f, bladeModeTimer_ - dt);
        if (bladeModeTimer_ <= 0.0f) {
            for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
                players_[id].state.stateFlags &= ~StateFlags::kBladeMode;
            }
        }
    }
    bool anyBladeMode = false;
    for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
        const HostPlayer& player = players_[id];
        if (player.present && player.active && (player.state.stateFlags & StateFlags::kAlive) != 0 &&
            (player.state.stateFlags & StateFlags::kBladeMode) != 0) {
            anyBladeMode = true;
            break;
        }
    }
    mission_.timeScale = anyBladeMode ? 0.25f : 1.0f;
}

void MockGameServer::updateEnemies(float dt) {
    const float enemyDt = dt * std::max(0.01f, mission_.timeScale);
    for (auto& entry : enemies_) {
        HostEnemy& enemy = entry.second;
        EnemyState& state = enemy.state;
        if ((state.flags & EnemyFlags::kAlive) == 0) {
            continue;
        }
        state.flags |= EnemyFlags::kAlive;
        if (enemy.attackAnimationTimer > 0.0f) {
            enemy.attackAnimationTimer = std::max(0.0f, enemy.attackAnimationTimer - enemyDt);
            if (enemy.attackAnimationTimer <= 0.0f) {
                state.flags &= ~EnemyFlags::kAttacking;
            }
        }
        enemy.attackCooldown = std::max(0.0f, enemy.attackCooldown - enemyDt);

        const PlayerId targetId = findNearestAlivePlayer(state.position);
        if (targetId == kInvalidPlayer) {
            state.velocity = {};
            state.aiState = 0;
            state.targetPlayerId = 0;
            continue;
        }
        HostPlayer* target = findHostPlayer(targetId);
        if (target == nullptr) {
            continue;
        }
        state.targetPlayerId = targetId;
        const float distance = distanceXZ(state.position, target->state.position);
        const bool boss = state.typeId == kBossType;
        const float attackRange = boss ? 2.4f : 1.8f;
        if (distance > attackRange) {
            const Vec3 direction = directionXZ(state.position, target->state.position);
            const float speed = boss ? 2.0f : 2.6f;
            state.velocity = direction * (speed * mission_.timeScale);
            state.position.x = std::clamp(state.position.x + state.velocity.x * dt,
                                          -kArenaHalfExtent, kArenaHalfExtent);
            state.position.z = std::clamp(state.position.z + state.velocity.z * dt,
                                          -kArenaHalfExtent, kArenaHalfExtent);
            state.position.y = 0.0f;
            state.yaw = normalizeYaw(std::atan2(direction.x, direction.z));
            state.aiState = 1;
        } else {
            state.velocity = {};
            state.aiState = 2;
            state.yaw = normalizeYaw(
                std::atan2(target->state.position.x - state.position.x,
                           target->state.position.z - state.position.z));
            if (enemy.attackCooldown <= 0.0f) {
                enemy.attackCooldown = boss ? 1.1f : 1.3f;
                enemy.attackAnimationTimer = 0.25f;
                state.flags |= EnemyFlags::kAttacking;
                applyDamageToPlayer(targetId, boss ? 18 : 10);
            }
        }
    }
}

void MockGameServer::updateBossPhase() {
    HostEnemy* boss = findBoss();
    if (boss == nullptr || (boss->state.flags & EnemyFlags::kAlive) == 0) {
        return;
    }
    const int32_t health = boss->state.health;
    const int32_t maxHealth = std::max(1, boss->state.maxHealth);
    if (mission_.bossPhase == 1 &&
        static_cast<float>(health) <= static_cast<float>(maxHealth) * kInitialBossPhaseThresholdHigh) {
        mission_.bossPhase = 2;
        mission_.checkpoint = 2;
        mission_.objectiveMask |= 2u;
        ++stats_.bossPhaseTransitions;
    }
    if (mission_.bossPhase == 2 &&
        static_cast<float>(health) <= static_cast<float>(maxHealth) * kInitialBossPhaseThresholdLow) {
        mission_.bossPhase = 3;
        mission_.checkpoint = 3;
        mission_.objectiveMask |= 4u;
        ++stats_.bossPhaseTransitions;
    }
}

void MockGameServer::destroyEnemy(EntityId entityId) {
    auto it = enemies_.find(entityId);
    if (it == enemies_.end()) {
        return;
    }
    const bool boss = it->second.state.typeId == kBossType;
    enemies_.erase(it);
    ++stats_.enemiesDestroyed;
    if (boss) {
        mission_.completed = 1;
        mission_.loading = 0;
        mission_.bossPhase = 4;
        mission_.checkpoint = 4;
        mission_.objectiveMask |= 8u;
        mission_.timeScale = 1.0f;
        bladeModeTimer_ = 0.0f;
        for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
            players_[id].state.stateFlags &= ~StateFlags::kBladeMode;
        }
        ++stats_.missionCompletions;
    }
}

void MockGameServer::updateMission(float dt) {
    (void)dt;
    if (!missionStarted_ || mission_.completed != 0) {
        return;
    }
    if (mission_.bossPhase == 0 && enemies_.empty()) {
        mission_.checkpoint = 1;
        mission_.objectiveMask |= 1u;
        spawnBoss();
    }
    updateBossPhase();
}

void MockGameServer::update(Millis nowMs) {
    if (!missionStarted_) {
        return;
    }
    ++serverTick_;
    const float dt = kSimulationDt;
    updateBladeMode(dt);
    for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
        updatePlayer(id, dt);
    }
    updateEnemies(dt);
    updateMission(dt);

    if (nowMs >= nextSnapshotMs_) {
        if (session_.activePlayerIds().empty()) {
            nextSnapshotMs_ = nowMs + 50;
            return;
        }
        const WorldSnapshot snapshot = buildSnapshot();
        storeSnapshotHistory(snapshot);
        sendSnapshots(nowMs);
        nextSnapshotMs_ = nowMs + static_cast<Millis>(1000.0 / kSnapshotRate);
    }
}

void MockGameServer::submitLocalInput(const InputCommand& input) {
    HostPlayer* player = findHostPlayer(1);
    if (player == nullptr) {
        return;
    }
    InputCommand command = input;
    command.sequence = ++localInputSequence_;
    command.clientTick = serverTick_;
    player->latestInput = command;
}

void MockGameServer::submitLocalAction(ActionType type) {
    ActionCommand action;
    action.actionSequence = ++localActionSequence_;
    action.clientTick = serverTick_;
    action.type = type;
    applyAction(1, action);
}

WorldSnapshot MockGameServer::buildSnapshot() const {
    WorldSnapshot snapshot;
    snapshot.tick = serverTick_;
    snapshot.serverTimeMs = 0;
    for (PlayerId id = 1; id <= kMaxPlayers; ++id) {
        const HostPlayer& player = players_[id];
        if (player.present && player.active && snapshot.playerCount < kMaxPlayers) {
            snapshot.players[snapshot.playerCount++] = player.state;
        }
    }
    for (const auto& entry : enemies_) {
        if (snapshot.enemyCount >= kMaxEnemies) {
            break;
        }
        if ((entry.second.state.flags & EnemyFlags::kAlive) != 0) {
            snapshot.enemies[snapshot.enemyCount++] = entry.second.state;
        }
    }
    snapshot.mission = mission_;
    return snapshot;
}

WorldSnapshot MockGameServer::snapshot() const { return buildSnapshot(); }

void MockGameServer::storeSnapshotHistory(const WorldSnapshot& snapshot) {
    if (snapshotHistory_.find(snapshot.tick) == snapshotHistory_.end()) {
        snapshotHistoryOrder_.push_back(snapshot.tick);
    }
    snapshotHistory_[snapshot.tick] = snapshot;
    while (snapshotHistoryOrder_.size() > 128) {
        const Tick oldest = snapshotHistoryOrder_.front();
        snapshotHistoryOrder_.pop_front();
        snapshotHistory_.erase(oldest);
    }
}

bool MockGameServer::sendSnapshotToPeer(PlayerId playerId, const WorldSnapshot& snapshot,
                                        Millis nowMs) {
    PeerReplication& replication = replication_[playerId];
    bool forceFull = replication.requestFull || replication.lastAckedSnapshot == 0;
    const WorldSnapshot* baseline = nullptr;
    if (!forceFull) {
        const auto found = snapshotHistory_.find(replication.lastAckedSnapshot);
        if (found == snapshotHistory_.end()) {
            forceFull = true;
        } else {
            baseline = &found->second;
        }
    }

    std::vector<uint8_t> encoded;
    bool encodedOk = encodeSnapshot(snapshot, baseline, forceFull, encoded);
    if (!encodedOk && !forceFull) {
        forceFull = true;
        baseline = nullptr;
        encodedOk = encodeSnapshot(snapshot, nullptr, true, encoded);
    }
    if (!encodedOk || encoded.empty() || encoded.size() > kMaxSnapshotBytes) {
        return false;
    }

    const size_t totalLength = encoded.size();
    const size_t chunkCount =
        (totalLength + kMaxSnapshotChunkPayload - 1) / kMaxSnapshotChunkPayload;
    if (chunkCount == 0 || chunkCount > 32 || totalLength > std::numeric_limits<uint16_t>::max()) {
        return false;
    }

    for (size_t index = 0; index < chunkCount; ++index) {
        const size_t offset = index * kMaxSnapshotChunkPayload;
        const size_t chunkLength = std::min(kMaxSnapshotChunkPayload, totalLength - offset);
        std::vector<uint8_t> body(8 + chunkLength, 0);
        Writer writer(body.data(), body.size());
        const bool ok = writer.writeU32(snapshot.tick) &&
                        writer.writeU8(static_cast<uint8_t>(index)) &&
                        writer.writeU8(static_cast<uint8_t>(chunkCount)) &&
                        writer.writeU16(static_cast<uint16_t>(totalLength)) &&
                        writer.writeBytes(encoded.data() + offset, chunkLength);
        if (!ok) {
            return false;
        }
        session_.sendSnapshot(playerId, body.data(), body.size(), nowMs);
        ++stats_.snapshotChunksSent;
    }

    ++stats_.snapshotsSent;
    if (forceFull) {
        ++stats_.fullSnapshotsSent;
        replication.lastAckedSnapshot = 0;
        replication.requestFull = false;
    } else {
        ++stats_.deltaSnapshotsSent;
    }
    return true;
}

void MockGameServer::sendSnapshots(Millis nowMs) {
    const WorldSnapshot current = buildSnapshot();
    for (PlayerId playerId : session_.activePlayerIds()) {
        if (playerId == kInvalidPlayer || playerId == 1) {
            continue;
        }
        auto& replication = replication_[playerId];
        (void)replication;
        if (!sendSnapshotToPeer(playerId, current, nowMs)) {
            // The next snapshot will retry. A failure is not a protocol violation.
        }
    }
}

void MockGameServer::onPeerConnected(PlayerId playerId, const std::string& name, bool resumed) {
    (void)name;
    if (playerId == kInvalidPlayer || playerId > kMaxPlayers || playerId == 1) {
        return;
    }
    if (!players_[playerId].present) {
        resetPlayerSlot(playerId);
    } else {
        players_[playerId].active = true;
    }
    if (missionStarted_ && (players_[playerId].state.stateFlags & StateFlags::kAlive) == 0 &&
        players_[playerId].state.health <= 0) {
        players_[playerId].state.respawnTimer = kRespawnDelaySeconds;
        players_[playerId].state.stateFlags |= StateFlags::kRespawning;
    }
    if (!resumed) {
        players_[playerId].state.lastProcessedActionSequence = 0;
    }
    players_[playerId].active = true;
    replication_[playerId] = PeerReplication{};
}

void MockGameServer::onPeerDisconnected(PlayerId playerId, const std::string& reason) {
    (void)reason;
    if (playerId == kInvalidPlayer || playerId > kMaxPlayers || playerId == 1) {
        return;
    }
    if (players_[playerId].present) {
        players_[playerId].active = false;
    }
}

void MockGameServer::onPeerExpired(PlayerId playerId) {
    if (playerId == kInvalidPlayer || playerId > kMaxPlayers || playerId == 1) {
        return;
    }
    players_[playerId] = HostPlayer{};
    replication_.erase(playerId);
}

void MockGameServer::onInput(PlayerId playerId, const InputCommand& command) {
    HostPlayer* player = findHostPlayer(playerId);
    if (player == nullptr || !player->active) {
        return;
    }
    player->latestInput = command;
}

void MockGameServer::onReliableMessage(PlayerId sender, ReliableChannel channel,
                                       GameMessageType type, const uint8_t* payload,
                                       size_t payloadLength) {
    (void)channel;
    if (type != GameMessageType::PlayerAction) {
        return;
    }
    ActionCommand action;
    if (!decodeActionCommand(payload, payloadLength, action)) {
        return;
    }
    applyAction(sender, action);
}

void MockGameServer::onSnapshotAck(PlayerId playerId, const SnapshotAck& ack) {
    auto it = replication_.find(playerId);
    if (it == replication_.end()) {
        return;
    }
    PeerReplication& replication = it->second;
    if (ack.requestFull) {
        replication.requestFull = true;
    }
    if (ack.tick != 0 &&
        (replication.lastAckedSnapshot == 0 ||
         sequenceGreater32(ack.tick, replication.lastAckedSnapshot))) {
        replication.lastAckedSnapshot = ack.tick;
    }
    if (!ack.requestFull) {
        replication.requestFull = false;
    }
}

MockGameClient::MockGameClient(ClientSession& session) : session_(session) {}

MockGameClient::~MockGameClient() = default;

void MockGameClient::resetReplication() {
    assemblies_ = {};
    snapshotHistory_.clear();
    snapshotHistoryOrder_.clear();
    lastAppliedTick_ = 0;
    hasAuthoritative_ = false;
    authoritative_ = WorldSnapshot{};
    pendingInputs_.clear();
    hasPrediction_ = false;
    predictedLocal_ = PlayerState{};
    pendingAck_ = true;
    requestFull_ = true;
}

void MockGameClient::onConnected(PlayerId localPlayerId, bool resumed) {
    (void)resumed;
    localPlayerId_ = localPlayerId;
    connected_ = true;
    resetReplication();
}

void MockGameClient::onDisconnected(const std::string& reason) {
    (void)reason;
    connected_ = false;
}

void MockGameClient::onHostLost(const std::string& reason) {
    (void)reason;
    connected_ = false;
}

void MockGameClient::onRejected(RejectReason reason, const std::string& message) {
    (void)reason;
    (void)message;
    connected_ = false;
}

const PlayerState* MockGameClient::findLocalPlayer(const WorldSnapshot& snapshot) const {
    for (uint8_t i = 0; i < snapshot.playerCount; ++i) {
        if (snapshot.players[i].playerId == localPlayerId_) {
            return &snapshot.players[i];
        }
    }
    return nullptr;
}

PlayerState* MockGameClient::findLocalPlayer(WorldSnapshot& snapshot) const {
    for (uint8_t i = 0; i < snapshot.playerCount; ++i) {
        if (snapshot.players[i].playerId == localPlayerId_) {
            return &snapshot.players[i];
        }
    }
    return nullptr;
}

void MockGameClient::reconcilePrediction() {
    if (!hasAuthoritative_ || localPlayerId_ == kInvalidPlayer) {
        hasPrediction_ = false;
        return;
    }
    const PlayerState* authoritativePlayer = findLocalPlayer(authoritative_);
    if (authoritativePlayer == nullptr) {
        hasPrediction_ = false;
        pendingInputs_.clear();
        return;
    }
    predictedLocal_ = *authoritativePlayer;
    hasPrediction_ = true;

    while (!pendingInputs_.empty() &&
           !sequenceGreater16(pendingInputs_.front().sequence,
                              authoritativePlayer->lastProcessedInputSequence)) {
        pendingInputs_.pop_front();
    }
    for (const InputCommand& input : pendingInputs_) {
        applyPlayerMovement(predictedLocal_, input, 1.0f / 60.0f);
    }
}

void MockGameClient::update(Millis nowMs) {
    if (!connected_) {
        return;
    }
    if (pendingAck_) {
        const SnapshotAck ack{lastAppliedTick_, requestFull_};
        session_.sendSnapshotAck(ack, nowMs);
        ++stats_.snapshotAcksSent;
        if (requestFull_) {
            ++stats_.fullSnapshotRequests;
        }
        pendingAck_ = false;
        requestFull_ = false;
    }
}

bool MockGameClient::submitInput(InputCommand input, Millis nowMs) {
    if (!connected_) {
        return false;
    }
    InputCommand command = input;
    command.sequence = nextInputSequence_++;
    command.clientTick = clientTick_++;
    pendingInputs_.push_back(command);
    if (pendingInputs_.size() > 128) {
        pendingInputs_.pop_front();
    }
    if (hasPrediction_) {
        applyPlayerMovement(predictedLocal_, command, 1.0f / 60.0f);
    }
    session_.sendInput(command, nowMs);
    lastSentInputSequence_ = command.sequence;
    ++stats_.inputsSent;
    return true;
}

bool MockGameClient::submitAction(ActionType type, Millis nowMs) {
    if (!connected_) {
        return false;
    }
    ActionCommand action;
    action.actionSequence = ++nextActionSequence_;
    action.clientTick = clientTick_;
    action.type = type;
    session_.sendAction(action, nowMs);
    ++stats_.actionsSent;
    return true;
}

void MockGameClient::processSnapshotBytes(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 8) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    Reader prefix(bytes.data(), bytes.size());
    Tick tick = 0;
    uint32_t baselineTick = 0;
    uint8_t flags = 0;
    uint8_t reserved = 0;
    if (!prefix.readU32(tick) || !prefix.readU32(baselineTick) || !prefix.readU8(flags) ||
        !prefix.readU8(reserved) || (flags & ~1u) != 0) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    const bool full = (flags & 1u) != 0;
    const WorldSnapshot* baseline = nullptr;
    if (!full) {
        const auto found = snapshotHistory_.find(baselineTick);
        if (found == snapshotHistory_.end()) {
            ++stats_.snapshotsDropped;
            pendingAck_ = true;
            requestFull_ = true;
            return;
        }
        baseline = &found->second;
    }

    WorldSnapshot decoded;
    bool wasFull = false;
    if (!decodeSnapshot(bytes.data(), bytes.size(), baseline, decoded, wasFull)) {
        ++stats_.snapshotsDropped;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    if (hasAuthoritative_ && lastAppliedTick_ != 0 &&
        !sequenceGreater32(decoded.tick, lastAppliedTick_) &&
        decoded.tick != lastAppliedTick_) {
        ++stats_.snapshotsDropped;
        return;
    }

    if (snapshotHistory_.find(decoded.tick) == snapshotHistory_.end()) {
        snapshotHistoryOrder_.push_back(decoded.tick);
    }
    snapshotHistory_[decoded.tick] = decoded;
    while (snapshotHistoryOrder_.size() > 128) {
        const Tick oldest = snapshotHistoryOrder_.front();
        snapshotHistoryOrder_.pop_front();
        snapshotHistory_.erase(oldest);
    }

    lastAppliedTick_ = decoded.tick;
    authoritative_ = decoded;
    hasAuthoritative_ = true;
    pendingAck_ = true;
    requestFull_ = false;
    ++stats_.snapshotsApplied;
    reconcilePrediction();
}

void MockGameClient::onSnapshot(const uint8_t* data, size_t length) {
    if (data == nullptr || length < 8) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    Reader reader(data, 8);
    Tick tick = 0;
    uint8_t index = 0;
    uint8_t count = 0;
    uint16_t totalLength = 0;
    if (!reader.readU32(tick) || !reader.readU8(index) || !reader.readU8(count) ||
        !reader.readU16(totalLength) || tick == 0 || count == 0 || count > 32 ||
        totalLength == 0 || totalLength > kMaxSnapshotBytes || index >= count) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    const size_t chunkPayloadLength = length - 8;
    const size_t requiredChunks =
        (static_cast<size_t>(totalLength) + kMaxSnapshotChunkPayload - 1) /
        kMaxSnapshotChunkPayload;
    if (requiredChunks == 0 || requiredChunks > 32 || count != requiredChunks) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    const size_t offset = static_cast<size_t>(index) * kMaxSnapshotChunkPayload;
    if (offset >= totalLength) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    const size_t expectedLength =
        std::min(kMaxSnapshotChunkPayload, static_cast<size_t>(totalLength) - offset);
    if (chunkPayloadLength != expectedLength) {
        ++stats_.malformedChunks;
        pendingAck_ = true;
        requestFull_ = true;
        return;
    }
    if (lastAppliedTick_ != 0 && !sequenceGreater32(tick, lastAppliedTick_)) {
        return;
    }

    SnapshotAssembly* slot = nullptr;
    for (auto& assembly : assemblies_) {
        if (assembly.used && assembly.tick == tick) {
            slot = &assembly;
            break;
        }
    }
    if (slot == nullptr) {
        for (auto& assembly : assemblies_) {
            if (!assembly.used) {
                slot = &assembly;
                break;
            }
        }
        if (slot == nullptr) {
            slot = &assemblies_[0];
            for (auto& assembly : assemblies_) {
                if (sequenceGreater32(assembly.tick, slot->tick)) {
                    slot = &assembly;
                }
            }
        }
        slot->used = true;
        slot->tick = tick;
        slot->chunkCount = count;
        slot->receivedChunks = 0;
        slot->totalLength = totalLength;
        slot->presentMask = 0;
        slot->bytes.assign(totalLength, 0);
    } else if (slot->chunkCount != count || slot->totalLength != totalLength) {
        ++stats_.malformedChunks;
        slot->used = false;
        return;
    }

    const uint32_t bit = uint32_t(1) << index;
    if ((slot->presentMask & bit) != 0) {
        ++stats_.duplicateChunks;
        return;
    }
    std::memcpy(slot->bytes.data() + offset, data + 8, chunkPayloadLength);
    slot->presentMask |= bit;
    ++slot->receivedChunks;
    ++stats_.snapshotChunksReceived;
    if (slot->receivedChunks == slot->chunkCount) {
        std::vector<uint8_t> complete = std::move(slot->bytes);
        slot->used = false;
        processSnapshotBytes(complete);
    }
}

bool MockGameClient::renderSnapshotAtTick(Tick renderTick, WorldSnapshot& output) const {
    if (snapshotHistory_.empty()) {
        return false;
    }
    auto upper = snapshotHistory_.lower_bound(renderTick);
    if (upper == snapshotHistory_.begin()) {
        output = upper->second;
        return true;
    }
    if (upper == snapshotHistory_.end()) {
        output = snapshotHistory_.rbegin()->second;
        return true;
    }
    if (upper->first == renderTick) {
        output = upper->second;
        return true;
    }
    auto before = upper;
    --before;
    const Tick beforeTick = before->first;
    const Tick afterTick = upper->first;
    const float alpha =
        afterTick == beforeTick
            ? 1.0f
            : static_cast<float>(renderTick - beforeTick) /
                  static_cast<float>(afterTick - beforeTick);
    output = interpolateSnapshots(before->second, upper->second, alpha);
    return true;
}

WorldSnapshot MockGameClient::renderedSnapshot() const {
    if (!hasAuthoritative_) {
        return WorldSnapshot{};
    }
    const Tick delay = 4;
    const Tick renderTick =
        lastAppliedTick_ > delay ? static_cast<Tick>(lastAppliedTick_ - delay) : lastAppliedTick_;
    WorldSnapshot rendered;
    if (!renderSnapshotAtTick(renderTick, rendered)) {
        rendered = authoritative_;
    }
    if (hasPrediction_) {
        if (PlayerState* local = findLocalPlayer(rendered); local != nullptr) {
            *local = predictedLocal_;
        }
    }
    return rendered;
}

void MockGameClient::onReliableMessage(PlayerId sender, ReliableChannel channel,
                                       GameMessageType type, const uint8_t* payload,
                                       size_t payloadLength) {
    (void)sender;
    (void)channel;
    (void)type;
    (void)payload;
    (void)payloadLength;
}

}  // namespace mgrr::online
