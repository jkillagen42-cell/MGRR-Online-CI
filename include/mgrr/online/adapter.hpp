#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "types.hpp"

namespace mgrr::online {

// The real-game adapter is intentionally narrow. Each capability can be disabled independently
// without stopping the networking, session, or mock-game subsystems.
enum class AdapterCapability : uint32_t {
    None = 0,
    DiscoverLocalPlayer = 1u << 0,
    SpawnRemotePlayer = 1u << 1,
    DestroyRemotePlayer = 1u << 2,
    ApplyPlayerState = 1u << 3,
    SpawnEnemy = 1u << 4,
    DestroyEnemy = 1u << 5,
    ApplyEnemyState = 1u << 6,
    ApplyMissionState = 1u << 7,
    CameraOwnership = 1u << 8,
    EnemyOwnership = 1u << 9,
    ObserveMission = 1u << 10,
};

inline AdapterCapability operator|(AdapterCapability a, AdapterCapability b) {
    return static_cast<AdapterCapability>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline bool hasCapability(AdapterCapability capabilities, AdapterCapability capability) {
    return (static_cast<uint32_t>(capabilities) & static_cast<uint32_t>(capability)) != 0;
}

struct AdapterResult {
    bool ok = false;
    std::string error;
};

class IGameAdapter {
public:
    virtual ~IGameAdapter() = default;

    virtual std::string_view name() const = 0;
    virtual bool isRealGameAdapter() const = 0;
    virtual AdapterCapability capabilities() const = 0;

    virtual AdapterResult initialize() = 0;
    virtual void shutdown() = 0;

    virtual AdapterResult discoverLocalPlayer(PlayerId& localPlayerId) {
        (void)localPlayerId;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult spawnRemotePlayer(const PlayerState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult destroyRemotePlayer(PlayerId playerId) {
        (void)playerId;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult applyRemotePlayerState(const PlayerState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult spawnEnemy(const EnemyState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult destroyEnemy(EntityId entityId) {
        (void)entityId;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult applyEnemyState(const EnemyState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult applyMissionState(const MissionState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult setCameraOwner(PlayerId playerId) {
        (void)playerId;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult setEnemyOwner(EntityId entityId, PlayerId playerId) {
        (void)entityId;
        (void)playerId;
        return {false, "not implemented by adapter"};
    }
    virtual AdapterResult observeMission(MissionState& state) {
        (void)state;
        return {false, "not implemented by adapter"};
    }
};

// A deliberately safe adapter for builds where no Windows game hooks are available.
// It compiles everywhere, touches no game memory, and disables every integration hook.
class NullGameAdapter final : public IGameAdapter {
public:
    std::string_view name() const override { return "null-adapter"; }
    bool isRealGameAdapter() const override { return false; }
    AdapterCapability capabilities() const override { return AdapterCapability::None; }
    AdapterResult initialize() override { return {true, {}}; }
    void shutdown() override {}
};

}  // namespace mgrr::online
