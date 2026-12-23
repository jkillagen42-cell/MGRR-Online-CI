#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "types.hpp"

namespace mgrr::online {

namespace PlayerField {
constexpr uint16_t kEntityId = 1u << 0;
constexpr uint16_t kCharacter = 1u << 1;
constexpr uint16_t kPosition = 1u << 2;
constexpr uint16_t kVelocity = 1u << 3;
constexpr uint16_t kYaw = 1u << 4;
constexpr uint16_t kHealth = 1u << 5;
constexpr uint16_t kAnimation = 1u << 6;
constexpr uint16_t kStateFlags = 1u << 7;
constexpr uint16_t kInputAck = 1u << 8;
constexpr uint16_t kActionAck = 1u << 9;
constexpr uint16_t kRespawnTimer = 1u << 10;
constexpr uint16_t kAll = kEntityId | kCharacter | kPosition | kVelocity | kYaw | kHealth |
                          kAnimation | kStateFlags | kInputAck | kActionAck | kRespawnTimer;
}  // namespace PlayerField

namespace EnemyField {
constexpr uint16_t kPosition = 1u << 0;
constexpr uint16_t kVelocity = 1u << 1;
constexpr uint16_t kYaw = 1u << 2;
constexpr uint16_t kHealth = 1u << 3;
constexpr uint16_t kMaxHealth = 1u << 4;
constexpr uint16_t kAiState = 1u << 5;
constexpr uint16_t kTarget = 1u << 6;
constexpr uint16_t kType = 1u << 7;
constexpr uint16_t kFlags = 1u << 8;
constexpr uint16_t kAll =
    kPosition | kVelocity | kYaw | kHealth | kMaxHealth | kAiState | kTarget | kType | kFlags;
}  // namespace EnemyField

namespace MissionField {
constexpr uint16_t kMissionId = 1u << 0;
constexpr uint16_t kCheckpoint = 1u << 1;
constexpr uint16_t kObjectiveMask = 1u << 2;
constexpr uint16_t kBossPhase = 1u << 3;
constexpr uint16_t kActiveQte = 1u << 4;
constexpr uint16_t kCompleted = 1u << 5;
constexpr uint16_t kLoading = 1u << 6;
constexpr uint16_t kTimeScale = 1u << 7;
constexpr uint16_t kAll = kMissionId | kCheckpoint | kObjectiveMask | kBossPhase | kActiveQte |
                          kCompleted | kLoading | kTimeScale;
}  // namespace MissionField

constexpr float kArenaHalfExtent = 28.0f;
constexpr float kMoveSpeed = 6.0f;
constexpr float kRespawnDelaySeconds = 2.0f;

void applyPlayerMovement(PlayerState& player, const InputCommand& input, float dt);
float normalizeYaw(float yaw);
float interpolateYaw(float from, float to, float alpha);
WorldSnapshot interpolateSnapshots(const WorldSnapshot& previous, const WorldSnapshot& current,
                                   float alpha);

bool encodeSnapshot(const WorldSnapshot& current, const WorldSnapshot* baseline, bool forceFull,
                    std::vector<uint8_t>& output);
bool decodeSnapshot(const uint8_t* data, size_t length, const WorldSnapshot* baseline,
                    WorldSnapshot& output, bool& wasFull);

}  // namespace mgrr::online
