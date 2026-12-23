#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace mgrr::online {

constexpr uint32_t kProtocolVersion = 1;
constexpr uint32_t kMagic = 0x4D47524Fu;  // "MGRO" little-endian on the wire.
constexpr uint32_t kMagicSwapped = 0x4F52474Du;

constexpr size_t kMaxDatagramBytes = 1200;
constexpr size_t kHeaderBytes = 44;
constexpr size_t kMaxDataFragmentBytes = 1100;
constexpr size_t kMaxReliableMessageBytes = 8192;
constexpr size_t kMaxSnapshotBytes = 16384;
constexpr size_t kMaxPlayers = 4;
constexpr size_t kMaxEnemies = 32;
constexpr double kTickRate = 60.0;
constexpr double kSnapshotRate = 20.0;
constexpr uint32_t kTickIntervalMs = 16;

using Tick = uint32_t;
using PlayerId = uint32_t;
using EntityId = uint32_t;
using EndpointId = uint32_t;
using Millis = uint64_t;

constexpr EndpointId kInvalidEndpoint = 0;
constexpr PlayerId kInvalidPlayer = 0;

enum class PacketType : uint8_t {
    Invalid = 0,
    Hello = 1,
    Challenge = 2,
    Response = 3,
    Welcome = 4,
    Reject = 5,
    Resume = 6,
    Ping = 7,
    Pong = 8,
    Ack = 9,
    Data = 10,
    Input = 11,
    Snapshot = 12,
    SnapshotAck = 13,
    Disconnect = 14,
};

enum class ReliableChannel : uint8_t {
    Ordered = 0,
    Unordered = 1,
};

enum class RejectReason : uint8_t {
    None = 0,
    VersionMismatch = 1,
    BadPassword = 2,
    SessionFull = 3,
    SessionExpired = 4,
    InvalidState = 5,
    RateLimited = 6,
};

enum class GameMessageType : uint8_t {
    Invalid = 0,
    PlayerAction = 1,
    Diagnostic = 2,
};

enum class ActionType : uint8_t {
    Attack = 1,
    HeavyAttack = 2,
    Dodge = 3,
    ToggleBladeMode = 4,
    Interact = 5,
    RespawnRequest = 6,
};

enum ButtonBits : uint32_t {
    kButtonBlock = 1u << 0,
    kButtonJump = 1u << 1,
    kButtonBladeHeld = 1u << 2,
    kButtonTarget = 1u << 3,
};

namespace StateFlags {
constexpr uint32_t kAlive = 1u << 0;
constexpr uint32_t kAttacking = 1u << 1;
constexpr uint32_t kBlocking = 1u << 2;
constexpr uint32_t kDodging = 1u << 3;
constexpr uint32_t kBladeMode = 1u << 4;
constexpr uint32_t kRespawning = 1u << 5;
constexpr uint32_t kInvulnerable = 1u << 6;
constexpr uint32_t kMoving = 1u << 7;
}  // namespace StateFlags

namespace EnemyFlags {
constexpr uint32_t kAlive = 1u << 0;
constexpr uint32_t kAttacking = 1u << 1;
constexpr uint32_t kBoss = 1u << 2;
}  // namespace EnemyFlags

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }

struct InputCommand {
    uint16_t sequence = 0;
    uint32_t clientTick = 0;
    int16_t moveX = 0;  // -32767..32767
    int16_t moveY = 0;  // -32767..32767
    uint32_t buttons = 0;
};

struct ActionCommand {
    uint32_t actionSequence = 0;
    uint32_t clientTick = 0;
    ActionType type = ActionType::Attack;
    uint8_t reserved = 0;
};

struct PlayerState {
    PlayerId playerId = kInvalidPlayer;
    EntityId entityId = 0;
    uint32_t characterId = 0;
    Vec3 position{};
    Vec3 velocity{};
    float yaw = 0.0f;
    int32_t health = 0;
    uint32_t animationState = 0;
    uint32_t stateFlags = 0;
    uint16_t lastProcessedInputSequence = 0;
    uint32_t lastProcessedActionSequence = 0;
    float respawnTimer = 0.0f;
};

struct EnemyState {
    EntityId entityId = 0;
    uint32_t typeId = 0;
    PlayerId targetPlayerId = 0;
    Vec3 position{};
    Vec3 velocity{};
    float yaw = 0.0f;
    int32_t health = 0;
    int32_t maxHealth = 0;
    uint32_t aiState = 0;
    uint32_t flags = 0;
};

struct MissionState {
    uint32_t missionId = 0;
    uint32_t checkpoint = 0;
    uint32_t objectiveMask = 0;
    uint32_t bossPhase = 0;
    uint32_t activeQte = 0;
    uint8_t completed = 0;
    uint8_t loading = 0;
    uint16_t reserved = 0;
    float timeScale = 1.0f;
};

struct WorldSnapshot {
    Tick tick = 0;
    uint32_t serverTimeMs = 0;
    PlayerState players[kMaxPlayers]{};
    uint8_t playerCount = 0;
    EnemyState enemies[kMaxEnemies]{};
    uint8_t enemyCount = 0;
    MissionState mission{};
};

struct SnapshotAck {
    Tick tick = 0;
    bool requestFull = false;
};

enum class LogLevel : uint8_t {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

using ByteBuffer = std::basic_string<uint8_t>;

}  // namespace mgrr::online
