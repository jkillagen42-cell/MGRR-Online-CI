#include "mgrr/online/game_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "mgrr/online/protocol.hpp"
#include "mgrr/online/wire.hpp"

namespace mgrr::online {
namespace {

bool sameFloat(float a, float b) {
    uint32_t x = 0;
    uint32_t y = 0;
    std::memcpy(&x, &a, sizeof(x));
    std::memcpy(&y, &b, sizeof(y));
    return x == y;
}

bool sameVec(const Vec3& a, const Vec3& b) {
    return sameFloat(a.x, b.x) && sameFloat(a.y, b.y) && sameFloat(a.z, b.z);
}

bool finiteVec(const Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

float sanitizeCoordinate(float value) {
    return std::clamp(value, -10000.0f, 10000.0f);
}

void sanitizeVec(Vec3& value) {
    value.x = sanitizeCoordinate(value.x);
    value.y = sanitizeCoordinate(value.y);
    value.z = sanitizeCoordinate(value.z);
}

template <typename T, size_t N>
bool containsId(const T (&items)[N], uint8_t count, uint32_t id) {
    for (uint8_t i = 0; i < count; ++i) {
        if (items[i].entityId == id) {
            return true;
        }
    }
    return false;
}

bool containsPlayer(const WorldSnapshot& world, PlayerId id) {
    for (uint8_t i = 0; i < world.playerCount; ++i) {
        if (world.players[i].playerId == id) {
            return true;
        }
    }
    return false;
}

bool containsEnemy(const WorldSnapshot& world, EntityId id) {
    for (uint8_t i = 0; i < world.enemyCount; ++i) {
        if (world.enemies[i].entityId == id) {
            return true;
        }
    }
    return false;
}

PlayerState* findPlayer(WorldSnapshot& world, PlayerId id) {
    for (uint8_t i = 0; i < world.playerCount; ++i) {
        if (world.players[i].playerId == id) {
            return &world.players[i];
        }
    }
    return nullptr;
}

const PlayerState* findPlayer(const WorldSnapshot& world, PlayerId id) {
    for (uint8_t i = 0; i < world.playerCount; ++i) {
        if (world.players[i].playerId == id) {
            return &world.players[i];
        }
    }
    return nullptr;
}

EnemyState* findEnemy(WorldSnapshot& world, EntityId id) {
    for (uint8_t i = 0; i < world.enemyCount; ++i) {
        if (world.enemies[i].entityId == id) {
            return &world.enemies[i];
        }
    }
    return nullptr;
}

const EnemyState* findEnemy(const WorldSnapshot& world, EntityId id) {
    for (uint8_t i = 0; i < world.enemyCount; ++i) {
        if (world.enemies[i].entityId == id) {
            return &world.enemies[i];
        }
    }
    return nullptr;
}

void removePlayer(WorldSnapshot& world, PlayerId id) {
    for (uint8_t i = 0; i < world.playerCount; ++i) {
        if (world.players[i].playerId == id) {
            for (uint8_t j = i; j + 1 < world.playerCount; ++j) {
                world.players[j] = world.players[j + 1];
            }
            if (world.playerCount > 0) {
                --world.playerCount;
                world.players[world.playerCount] = PlayerState{};
            }
            return;
        }
    }
}

void removeEnemy(WorldSnapshot& world, EntityId id) {
    for (uint8_t i = 0; i < world.enemyCount; ++i) {
        if (world.enemies[i].entityId == id) {
            for (uint8_t j = i; j + 1 < world.enemyCount; ++j) {
                world.enemies[j] = world.enemies[j + 1];
            }
            if (world.enemyCount > 0) {
                --world.enemyCount;
                world.enemies[world.enemyCount] = EnemyState{};
            }
            return;
        }
    }
}

uint16_t computePlayerMask(const PlayerState& player, const PlayerState* baseline) {
    if (baseline == nullptr) {
        return PlayerField::kAll;
    }
    uint16_t mask = 0;
    if (player.entityId != baseline->entityId) mask |= PlayerField::kEntityId;
    if (player.characterId != baseline->characterId) mask |= PlayerField::kCharacter;
    if (!sameVec(player.position, baseline->position)) mask |= PlayerField::kPosition;
    if (!sameVec(player.velocity, baseline->velocity)) mask |= PlayerField::kVelocity;
    if (!sameFloat(player.yaw, baseline->yaw)) mask |= PlayerField::kYaw;
    if (player.health != baseline->health) mask |= PlayerField::kHealth;
    if (player.animationState != baseline->animationState) mask |= PlayerField::kAnimation;
    if (player.stateFlags != baseline->stateFlags) mask |= PlayerField::kStateFlags;
    if (player.lastProcessedInputSequence != baseline->lastProcessedInputSequence) {
        mask |= PlayerField::kInputAck;
    }
    if (player.lastProcessedActionSequence != baseline->lastProcessedActionSequence) {
        mask |= PlayerField::kActionAck;
    }
    if (!sameFloat(player.respawnTimer, baseline->respawnTimer)) {
        mask |= PlayerField::kRespawnTimer;
    }
    return mask;
}

uint16_t computeEnemyMask(const EnemyState& enemy, const EnemyState* baseline) {
    if (baseline == nullptr) {
        return EnemyField::kAll;
    }
    uint16_t mask = 0;
    if (!sameVec(enemy.position, baseline->position)) mask |= EnemyField::kPosition;
    if (!sameVec(enemy.velocity, baseline->velocity)) mask |= EnemyField::kVelocity;
    if (!sameFloat(enemy.yaw, baseline->yaw)) mask |= EnemyField::kYaw;
    if (enemy.health != baseline->health) mask |= EnemyField::kHealth;
    if (enemy.maxHealth != baseline->maxHealth) mask |= EnemyField::kMaxHealth;
    if (enemy.aiState != baseline->aiState) mask |= EnemyField::kAiState;
    if (enemy.targetPlayerId != baseline->targetPlayerId) mask |= EnemyField::kTarget;
    if (enemy.typeId != baseline->typeId) mask |= EnemyField::kType;
    if (enemy.flags != baseline->flags) mask |= EnemyField::kFlags;
    return mask;
}

uint16_t computeMissionMask(const MissionState& mission, const MissionState* baseline) {
    if (baseline == nullptr) {
        return MissionField::kAll;
    }
    uint16_t mask = 0;
    if (mission.missionId != baseline->missionId) mask |= MissionField::kMissionId;
    if (mission.checkpoint != baseline->checkpoint) mask |= MissionField::kCheckpoint;
    if (mission.objectiveMask != baseline->objectiveMask) mask |= MissionField::kObjectiveMask;
    if (mission.bossPhase != baseline->bossPhase) mask |= MissionField::kBossPhase;
    if (mission.activeQte != baseline->activeQte) mask |= MissionField::kActiveQte;
    if (mission.completed != baseline->completed) mask |= MissionField::kCompleted;
    if (mission.loading != baseline->loading) mask |= MissionField::kLoading;
    if (!sameFloat(mission.timeScale, baseline->timeScale)) mask |= MissionField::kTimeScale;
    return mask;
}

void writePlayerFields(Writer& writer, const PlayerState& player, uint16_t mask) {
    if (mask & PlayerField::kEntityId) writer.writeU32(player.entityId);
    if (mask & PlayerField::kCharacter) writer.writeU32(player.characterId);
    if (mask & PlayerField::kPosition) {
        writer.writeF32(player.position.x);
        writer.writeF32(player.position.y);
        writer.writeF32(player.position.z);
    }
    if (mask & PlayerField::kVelocity) {
        writer.writeF32(player.velocity.x);
        writer.writeF32(player.velocity.y);
        writer.writeF32(player.velocity.z);
    }
    if (mask & PlayerField::kYaw) writer.writeF32(player.yaw);
    if (mask & PlayerField::kHealth) writer.writeI32(player.health);
    if (mask & PlayerField::kAnimation) writer.writeU32(player.animationState);
    if (mask & PlayerField::kStateFlags) writer.writeU32(player.stateFlags);
    if (mask & PlayerField::kInputAck) writer.writeU16(player.lastProcessedInputSequence);
    if (mask & PlayerField::kActionAck) writer.writeU32(player.lastProcessedActionSequence);
    if (mask & PlayerField::kRespawnTimer) writer.writeF32(player.respawnTimer);
}

void writeEnemyFields(Writer& writer, const EnemyState& enemy, uint16_t mask) {
    if (mask & EnemyField::kPosition) {
        writer.writeF32(enemy.position.x);
        writer.writeF32(enemy.position.y);
        writer.writeF32(enemy.position.z);
    }
    if (mask & EnemyField::kVelocity) {
        writer.writeF32(enemy.velocity.x);
        writer.writeF32(enemy.velocity.y);
        writer.writeF32(enemy.velocity.z);
    }
    if (mask & EnemyField::kYaw) writer.writeF32(enemy.yaw);
    if (mask & EnemyField::kHealth) writer.writeI32(enemy.health);
    if (mask & EnemyField::kMaxHealth) writer.writeI32(enemy.maxHealth);
    if (mask & EnemyField::kAiState) writer.writeU32(enemy.aiState);
    if (mask & EnemyField::kTarget) writer.writeU32(enemy.targetPlayerId);
    if (mask & EnemyField::kType) writer.writeU32(enemy.typeId);
    if (mask & EnemyField::kFlags) writer.writeU32(enemy.flags);
}

void writeMissionFields(Writer& writer, const MissionState& mission, uint16_t mask) {
    if (mask & MissionField::kMissionId) writer.writeU32(mission.missionId);
    if (mask & MissionField::kCheckpoint) writer.writeU32(mission.checkpoint);
    if (mask & MissionField::kObjectiveMask) writer.writeU32(mission.objectiveMask);
    if (mask & MissionField::kBossPhase) writer.writeU32(mission.bossPhase);
    if (mask & MissionField::kActiveQte) writer.writeU32(mission.activeQte);
    if (mask & MissionField::kCompleted) writer.writeU8(mission.completed);
    if (mask & MissionField::kLoading) writer.writeU8(mission.loading);
    if (mask & MissionField::kTimeScale) writer.writeF32(mission.timeScale);
}

bool readPlayerFields(Reader& reader, PlayerState& player, uint16_t mask, bool isNew) {
    if (isNew && mask != PlayerField::kAll) {
        return false;
    }
    if (mask & PlayerField::kEntityId) {
        if (!reader.readU32(player.entityId)) return false;
    }
    if (mask & PlayerField::kCharacter) {
        if (!reader.readU32(player.characterId)) return false;
    }
    if (mask & PlayerField::kPosition) {
        if (!reader.readF32(player.position.x) || !reader.readF32(player.position.y) ||
            !reader.readF32(player.position.z) || !finiteVec(player.position)) {
            return false;
        }
        sanitizeVec(player.position);
    }
    if (mask & PlayerField::kVelocity) {
        if (!reader.readF32(player.velocity.x) || !reader.readF32(player.velocity.y) ||
            !reader.readF32(player.velocity.z) || !finiteVec(player.velocity)) {
            return false;
        }
        sanitizeVec(player.velocity);
    }
    if (mask & PlayerField::kYaw) {
        if (!reader.readF32(player.yaw) || !std::isfinite(player.yaw)) return false;
        player.yaw = normalizeYaw(player.yaw);
    }
    if (mask & PlayerField::kHealth) {
        if (!reader.readI32(player.health)) return false;
    }
    if (mask & PlayerField::kAnimation) {
        if (!reader.readU32(player.animationState)) return false;
    }
    if (mask & PlayerField::kStateFlags) {
        if (!reader.readU32(player.stateFlags)) return false;
    }
    if (mask & PlayerField::kInputAck) {
        if (!reader.readU16(player.lastProcessedInputSequence)) return false;
    }
    if (mask & PlayerField::kActionAck) {
        if (!reader.readU32(player.lastProcessedActionSequence)) return false;
    }
    if (mask & PlayerField::kRespawnTimer) {
        if (!reader.readF32(player.respawnTimer) || !std::isfinite(player.respawnTimer)) {
            return false;
        }
        player.respawnTimer = std::clamp(player.respawnTimer, 0.0f, 60.0f);
    }
    return true;
}

bool readEnemyFields(Reader& reader, EnemyState& enemy, uint16_t mask, bool isNew) {
    if (isNew && mask != EnemyField::kAll) {
        return false;
    }
    if (mask & EnemyField::kPosition) {
        if (!reader.readF32(enemy.position.x) || !reader.readF32(enemy.position.y) ||
            !reader.readF32(enemy.position.z) || !finiteVec(enemy.position)) {
            return false;
        }
        sanitizeVec(enemy.position);
    }
    if (mask & EnemyField::kVelocity) {
        if (!reader.readF32(enemy.velocity.x) || !reader.readF32(enemy.velocity.y) ||
            !reader.readF32(enemy.velocity.z) || !finiteVec(enemy.velocity)) {
            return false;
        }
        sanitizeVec(enemy.velocity);
    }
    if (mask & EnemyField::kYaw) {
        if (!reader.readF32(enemy.yaw) || !std::isfinite(enemy.yaw)) return false;
        enemy.yaw = normalizeYaw(enemy.yaw);
    }
    if (mask & EnemyField::kHealth) {
        if (!reader.readI32(enemy.health)) return false;
    }
    if (mask & EnemyField::kMaxHealth) {
        if (!reader.readI32(enemy.maxHealth)) return false;
    }
    if (mask & EnemyField::kAiState) {
        if (!reader.readU32(enemy.aiState)) return false;
    }
    if (mask & EnemyField::kTarget) {
        if (!reader.readU32(enemy.targetPlayerId)) return false;
    }
    if (mask & EnemyField::kType) {
        if (!reader.readU32(enemy.typeId)) return false;
    }
    if (mask & EnemyField::kFlags) {
        if (!reader.readU32(enemy.flags)) return false;
    }
    return true;
}

bool readMissionFields(Reader& reader, MissionState& mission, uint16_t mask) {
    if (mask & MissionField::kMissionId) {
        if (!reader.readU32(mission.missionId)) return false;
    }
    if (mask & MissionField::kCheckpoint) {
        if (!reader.readU32(mission.checkpoint)) return false;
    }
    if (mask & MissionField::kObjectiveMask) {
        if (!reader.readU32(mission.objectiveMask)) return false;
    }
    if (mask & MissionField::kBossPhase) {
        if (!reader.readU32(mission.bossPhase)) return false;
    }
    if (mask & MissionField::kActiveQte) {
        if (!reader.readU32(mission.activeQte)) return false;
    }
    if (mask & MissionField::kCompleted) {
        if (!reader.readU8(mission.completed) || mission.completed > 1) return false;
    }
    if (mask & MissionField::kLoading) {
        if (!reader.readU8(mission.loading) || mission.loading > 1) return false;
    }
    if (mask & MissionField::kTimeScale) {
        if (!reader.readF32(mission.timeScale) || !std::isfinite(mission.timeScale)) return false;
        mission.timeScale = std::clamp(mission.timeScale, 0.01f, 10.0f);
    }
    return true;
}

}  // namespace

float normalizeYaw(float yaw) {
    if (!std::isfinite(yaw)) {
        return 0.0f;
    }
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kTwoPi = kPi * 2.0f;
    float result = std::fmod(yaw, kTwoPi);
    if (result > kPi) result -= kTwoPi;
    if (result < -kPi) result += kTwoPi;
    return result;
}

float interpolateYaw(float from, float to, float alpha) {
    const float delta = normalizeYaw(to - from);
    return normalizeYaw(from + delta * std::clamp(alpha, 0.0f, 1.0f));
}

void applyPlayerMovement(PlayerState& player, const InputCommand& input, float dt) {
    const bool canMove = (player.stateFlags & StateFlags::kAlive) != 0 &&
                         (player.stateFlags & StateFlags::kRespawning) == 0;
    float x = static_cast<float>(input.moveX) / 32767.0f;
    float z = static_cast<float>(input.moveY) / 32767.0f;
    const float length = std::sqrt(x * x + z * z);
    if (length > 1.0f) {
        x /= length;
        z /= length;
    }
    if (!canMove || (std::fabs(x) < 0.001f && std::fabs(z) < 0.001f)) {
        player.velocity = {};
        player.stateFlags &= ~StateFlags::kMoving;
        return;
    }

    player.velocity = {x * kMoveSpeed, 0.0f, z * kMoveSpeed};
    player.position.x = std::clamp(player.position.x + player.velocity.x * dt,
                                   -kArenaHalfExtent, kArenaHalfExtent);
    player.position.z = std::clamp(player.position.z + player.velocity.z * dt,
                                   -kArenaHalfExtent, kArenaHalfExtent);
    player.position.y = 0.0f;
    player.yaw = normalizeYaw(std::atan2(player.velocity.x, player.velocity.z));
    player.stateFlags |= StateFlags::kMoving;
}

WorldSnapshot interpolateSnapshots(const WorldSnapshot& previous, const WorldSnapshot& current,
                                   float alpha) {
    const float clampedAlpha = std::clamp(alpha, 0.0f, 1.0f);
    WorldSnapshot result = current;
    for (uint8_t i = 0; i < current.playerCount; ++i) {
        PlayerState& player = result.players[i];
        if (const PlayerState* before = findPlayer(previous, player.playerId); before != nullptr) {
            player.position = before->position + (player.position - before->position) * clampedAlpha;
            player.velocity = before->velocity + (player.velocity - before->velocity) * clampedAlpha;
            player.yaw = interpolateYaw(before->yaw, player.yaw, clampedAlpha);
            player.position.y = 0.0f;
        }
    }
    for (uint8_t i = 0; i < current.enemyCount; ++i) {
        EnemyState& enemy = result.enemies[i];
        if (const EnemyState* before = findEnemy(previous, enemy.entityId); before != nullptr) {
            enemy.position = before->position + (enemy.position - before->position) * clampedAlpha;
            enemy.velocity = before->velocity + (enemy.velocity - before->velocity) * clampedAlpha;
            enemy.yaw = interpolateYaw(before->yaw, enemy.yaw, clampedAlpha);
        }
    }
    return result;
}

bool encodeSnapshot(const WorldSnapshot& current, const WorldSnapshot* baseline, bool forceFull,
                    std::vector<uint8_t>& output) {
    if (current.playerCount > kMaxPlayers || current.enemyCount > kMaxEnemies) {
        return false;
    }
    for (uint8_t i = 0; i < current.playerCount; ++i) {
        if (current.players[i].playerId == kInvalidPlayer) {
            return false;
        }
        for (uint8_t j = i + 1; j < current.playerCount; ++j) {
            if (current.players[i].playerId == current.players[j].playerId) {
                return false;
            }
        }
    }
    for (uint8_t i = 0; i < current.enemyCount; ++i) {
        if (current.enemies[i].entityId == 0) {
            return false;
        }
        for (uint8_t j = i + 1; j < current.enemyCount; ++j) {
            if (current.enemies[i].entityId == current.enemies[j].entityId) {
                return false;
            }
        }
    }

    const bool full = forceFull || baseline == nullptr;
    if (!full && baseline->tick != current.tick && baseline->tick != 0) {
        // The caller may use any older tick; this guard only documents intent.
    }
    const uint32_t baselineTick = full ? 0u : baseline->tick;

    std::array<uint16_t, kMaxPlayers> playerMasks{};
    std::array<uint8_t, kMaxPlayers> includedPlayers{};
    size_t includedPlayerCount = 0;
    for (uint8_t i = 0; i < current.playerCount; ++i) {
        const PlayerState* basePlayer = full ? nullptr : findPlayer(*baseline, current.players[i].playerId);
        const uint16_t mask = full ? PlayerField::kAll : computePlayerMask(current.players[i], basePlayer);
        playerMasks[i] = mask;
        if (full || mask != 0) {
            includedPlayers[includedPlayerCount++] = i;
        }
    }

    std::array<uint16_t, kMaxEnemies> enemyMasks{};
    std::array<uint8_t, kMaxEnemies> includedEnemies{};
    size_t includedEnemyCount = 0;
    for (uint8_t i = 0; i < current.enemyCount; ++i) {
        const EnemyState* baseEnemy = full ? nullptr : findEnemy(*baseline, current.enemies[i].entityId);
        const uint16_t mask = full ? EnemyField::kAll : computeEnemyMask(current.enemies[i], baseEnemy);
        enemyMasks[i] = mask;
        if (full || mask != 0) {
            includedEnemies[includedEnemyCount++] = i;
        }
    }

    std::vector<uint32_t> removedPlayers;
    std::vector<uint32_t> removedEnemies;
    if (!full) {
        for (uint8_t i = 0; i < baseline->playerCount; ++i) {
            if (!containsPlayer(current, baseline->players[i].playerId)) {
                removedPlayers.push_back(baseline->players[i].playerId);
            }
        }
        for (uint8_t i = 0; i < baseline->enemyCount; ++i) {
            if (!containsEnemy(current, baseline->enemies[i].entityId)) {
                removedEnemies.push_back(baseline->enemies[i].entityId);
            }
        }
    }

    std::vector<uint8_t> buffer(kMaxSnapshotBytes, 0);
    Writer writer(buffer.data(), buffer.size());
    writer.writeU32(current.tick);
    writer.writeU32(baselineTick);
    writer.writeU8(full ? 1u : 0u);
    writer.writeU8(0);

    const MissionState* baseMission = full ? nullptr : &baseline->mission;
    const uint16_t missionMask = full ? MissionField::kAll
                                      : computeMissionMask(current.mission, baseMission);
    writer.writeU16(missionMask);
    writeMissionFields(writer, current.mission, missionMask);

    writer.writeU8(static_cast<uint8_t>(removedPlayers.size()));
    for (uint32_t id : removedPlayers) writer.writeU32(id);
    writer.writeU8(static_cast<uint8_t>(removedEnemies.size()));
    for (uint32_t id : removedEnemies) writer.writeU32(id);

    writer.writeU8(static_cast<uint8_t>(includedPlayerCount));
    for (size_t n = 0; n < includedPlayerCount; ++n) {
        const uint8_t index = includedPlayers[n];
        writer.writeU32(current.players[index].playerId);
        writer.writeU16(playerMasks[index]);
        writePlayerFields(writer, current.players[index], playerMasks[index]);
    }
    writer.writeU8(static_cast<uint8_t>(includedEnemyCount));
    for (size_t n = 0; n < includedEnemyCount; ++n) {
        const uint8_t index = includedEnemies[n];
        writer.writeU32(current.enemies[index].entityId);
        writer.writeU16(enemyMasks[index]);
        writeEnemyFields(writer, current.enemies[index], enemyMasks[index]);
    }

    if (!writer.ok()) {
        return false;
    }
    output.assign(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(writer.size()));
    return true;
}

bool decodeSnapshot(const uint8_t* data, size_t length, const WorldSnapshot* baseline,
                    WorldSnapshot& output, bool& wasFull) {
    if (data == nullptr || length < 8) {
        return false;
    }
    Reader reader(data, length);
    Tick tick = 0;
    uint32_t baselineTick = 0;
    uint8_t flags = 0;
    uint8_t reserved = 0;
    if (!reader.readU32(tick) || !reader.readU32(baselineTick) || !reader.readU8(flags) ||
        !reader.readU8(reserved) || (flags & ~1u) != 0) {
        return false;
    }
    const bool full = (flags & 1u) != 0;
    wasFull = full;
    if (!full) {
        if (baseline == nullptr || baseline->tick != baselineTick) {
            return false;
        }
        if (length > kMaxSnapshotBytes) {
            return false;
        }
    }

    WorldSnapshot result;
    if (!full) {
        result = *baseline;
    }
    result.tick = tick;

    uint16_t missionMask = 0;
    if (!reader.readU16(missionMask) || (missionMask & ~MissionField::kAll) != 0) {
        return false;
    }
    if (!readMissionFields(reader, result.mission, missionMask)) {
        return false;
    }

    uint8_t removedPlayerCount = 0;
    if (!reader.readU8(removedPlayerCount) || removedPlayerCount > kMaxPlayers) {
        return false;
    }
    for (uint8_t i = 0; i < removedPlayerCount; ++i) {
        uint32_t id = 0;
        if (!reader.readU32(id) || id == 0) return false;
        removePlayer(result, id);
    }

    uint8_t removedEnemyCount = 0;
    if (!reader.readU8(removedEnemyCount) || removedEnemyCount > kMaxEnemies) {
        return false;
    }
    for (uint8_t i = 0; i < removedEnemyCount; ++i) {
        uint32_t id = 0;
        if (!reader.readU32(id) || id == 0) return false;
        removeEnemy(result, id);
    }

    uint8_t playerEntries = 0;
    if (!reader.readU8(playerEntries) || playerEntries > kMaxPlayers) {
        return false;
    }
    std::array<uint32_t, kMaxPlayers> seenPlayers{};
    uint8_t seenPlayerCount = 0;
    for (uint8_t i = 0; i < playerEntries; ++i) {
        uint32_t playerId = 0;
        uint16_t mask = 0;
        if (!reader.readU32(playerId) || !reader.readU16(mask) || playerId == 0 ||
            (mask & ~PlayerField::kAll) != 0) {
            return false;
        }
        for (uint8_t j = 0; j < seenPlayerCount; ++j) {
            if (seenPlayers[j] == playerId) return false;
        }
        seenPlayers[seenPlayerCount++] = playerId;

        PlayerState* existing = findPlayer(result, playerId);
        const bool isNew = existing == nullptr;
        PlayerState* target = existing;
        if (isNew) {
            if (result.playerCount >= kMaxPlayers) return false;
            target = &result.players[result.playerCount];
            *target = PlayerState{};
            target->playerId = playerId;
            if (!readPlayerFields(reader, *target, mask, true)) return false;
            ++result.playerCount;
        } else if (!readPlayerFields(reader, *target, mask, false)) {
            return false;
        }
        if (target->entityId == 0) {
            target->entityId = target->playerId;
        }
    }

    uint8_t enemyEntries = 0;
    if (!reader.readU8(enemyEntries) || enemyEntries > kMaxEnemies) {
        return false;
    }
    std::array<uint32_t, kMaxEnemies> seenEnemies{};
    uint8_t seenEnemyCount = 0;
    for (uint8_t i = 0; i < enemyEntries; ++i) {
        uint32_t entityId = 0;
        uint16_t mask = 0;
        if (!reader.readU32(entityId) || !reader.readU16(mask) || entityId == 0 ||
            (mask & ~EnemyField::kAll) != 0) {
            return false;
        }
        for (uint8_t j = 0; j < seenEnemyCount; ++j) {
            if (seenEnemies[j] == entityId) return false;
        }
        seenEnemies[seenEnemyCount++] = entityId;

        EnemyState* existing = findEnemy(result, entityId);
        const bool isNew = existing == nullptr;
        EnemyState* target = existing;
        if (isNew) {
            if (result.enemyCount >= kMaxEnemies) return false;
            target = &result.enemies[result.enemyCount];
            *target = EnemyState{};
            target->entityId = entityId;
            if (!readEnemyFields(reader, *target, mask, true)) return false;
            ++result.enemyCount;
        } else if (!readEnemyFields(reader, *target, mask, false)) {
            return false;
        }
    }

    if (!reader.ok() || !reader.atEnd()) {
        return false;
    }
    output = result;
    return true;
}

}  // namespace mgrr::online
