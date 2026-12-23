#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "mgrr/online/game_state.hpp"
#include "mgrr/online/session.hpp"
#include "mgrr/online/types.hpp"

namespace mgrr::online {

constexpr size_t kMaxSnapshotChunkPayload = kMaxDatagramBytes - kHeaderBytes - 8;
constexpr uint32_t kInitialEnemyCount = 2;
constexpr int32_t kPlayerMaxHealth = 100;
constexpr int32_t kEnemyHealth = 50;
constexpr int32_t kBossHealth = 240;
constexpr uint32_t kEnemyTypeGrunt = 1;
constexpr uint32_t kBossType = 9001;

struct MockGameStats {
    uint64_t snapshotsSent = 0;
    uint64_t fullSnapshotsSent = 0;
    uint64_t deltaSnapshotsSent = 0;
    uint64_t snapshotChunksSent = 0;
    uint64_t snapshotChunksReceived = 0;
    uint64_t snapshotsApplied = 0;
    uint64_t snapshotsDropped = 0;
    uint64_t malformedChunks = 0;
    uint64_t enemiesSpawned = 0;
    uint64_t enemiesDestroyed = 0;
    uint64_t damageEvents = 0;
    uint64_t playerDeaths = 0;
    uint64_t playerRespawns = 0;
    uint64_t bossPhaseTransitions = 0;
    uint64_t missionCompletions = 0;
};

class MockGameServer : public ISessionObserver {
public:
    explicit MockGameServer(HostSession& session);

    void startMission(Millis nowMs);
    void update(Millis nowMs);
    void submitLocalInput(const InputCommand& input);
    void submitLocalAction(ActionType type);

    WorldSnapshot snapshot() const;
    bool missionStarted() const { return missionStarted_; }
    bool missionCompleted() const { return mission_.completed != 0; }
    uint32_t serverTick() const { return serverTick_; }
    uint32_t bossPhase() const { return mission_.bossPhase; }
    size_t enemyCount() const { return enemies_.size(); }
    const MockGameStats& stats() const { return stats_; }

    void onPeerConnected(PlayerId playerId, const std::string& name, bool resumed) override;
    void onPeerDisconnected(PlayerId playerId, const std::string& reason) override;
    void onPeerExpired(PlayerId playerId) override;
    void onInput(PlayerId playerId, const InputCommand& command) override;
    void onReliableMessage(PlayerId sender, ReliableChannel channel, GameMessageType type,
                           const uint8_t* payload, size_t payloadLength) override;
    void onSnapshotAck(PlayerId playerId, const SnapshotAck& ack) override;

private:
    struct HostPlayer {
        bool present = false;
        bool active = false;
        PlayerState state{};
        InputCommand latestInput{};
        float attackCooldown = 0.0f;
        float attackAnimationTimer = 0.0f;
        float dodgeTimer = 0.0f;
        float invulnerabilityTimer = 0.0f;
        float respawnTimer = 0.0f;
    };

    struct HostEnemy {
        EnemyState state{};
        float attackCooldown = 0.0f;
        float attackAnimationTimer = 0.0f;
    };

    struct PeerReplication {
        Tick lastAckedSnapshot = 0;
        bool requestFull = true;
    };

    void initializeHostPlayer();
    void resetPlayerSlot(PlayerId playerId);
    void respawnPlayer(PlayerId playerId);
    void killPlayer(PlayerId playerId);
    void applyDamageToPlayer(PlayerId playerId, int32_t damage);
    void applyAction(PlayerId playerId, const ActionCommand& action);
    void updatePlayer(PlayerId playerId, float dt);
    void updateEnemies(float dt);
    void updateMission(float dt);
    void updateBladeMode(float dt);
    void spawnInitialWave();
    void spawnBoss();
    bool spawnEnemy(uint32_t typeId, float x, float z, int32_t health);
    void destroyEnemy(EntityId entityId);
    void updateBossPhase();
    WorldSnapshot buildSnapshot() const;
    void storeSnapshotHistory(const WorldSnapshot& snapshot);
    void sendSnapshots(Millis nowMs);
    bool sendSnapshotToPeer(PlayerId playerId, const WorldSnapshot& snapshot, Millis nowMs);
    HostPlayer* findHostPlayer(PlayerId playerId);
    HostEnemy* findNearestEnemy(const Vec3& position, float maxDistance);
    PlayerId findNearestAlivePlayer(const Vec3& position) const;
    Vec3 spawnPositionFor(PlayerId playerId) const;
    HostEnemy* findBoss();
    const HostEnemy* findBoss() const;

    HostSession& session_;
    bool missionStarted_ = false;
    uint32_t serverTick_ = 0;
    uint32_t nextEnemyEntityId_ = 100;
    uint32_t localInputSequence_ = 0;
    uint32_t localActionSequence_ = 0;
    float bladeModeTimer_ = 0.0f;
    Millis nextSnapshotMs_ = 0;
    std::array<HostPlayer, kMaxPlayers + 1> players_{};
    std::map<EntityId, HostEnemy> enemies_{};
    MissionState mission_{};
    std::map<PlayerId, PeerReplication> replication_{};
    std::map<Tick, WorldSnapshot> snapshotHistory_{};
    std::deque<Tick> snapshotHistoryOrder_;
    MockGameStats stats_{};
};

struct MockClientStatistics {
    uint64_t snapshotChunksReceived = 0;
    uint64_t malformedChunks = 0;
    uint64_t duplicateChunks = 0;
    uint64_t snapshotsApplied = 0;
    uint64_t snapshotsDropped = 0;
    uint64_t snapshotAcksSent = 0;
    uint64_t fullSnapshotRequests = 0;
    uint64_t inputsSent = 0;
    uint64_t actionsSent = 0;
};

class MockGameClient : public ISessionObserver {
public:
    explicit MockGameClient(ClientSession& session);
    ~MockGameClient() override;

    void update(Millis nowMs);
    bool submitInput(InputCommand input, Millis nowMs);
    bool submitAction(ActionType type, Millis nowMs);

    bool hasAuthoritativeSnapshot() const { return hasAuthoritative_; }
    const WorldSnapshot& authoritativeSnapshot() const { return authoritative_; }
    WorldSnapshot renderedSnapshot() const;
    bool renderSnapshotAtTick(Tick renderTick, WorldSnapshot& output) const;
    bool hasPrediction() const { return hasPrediction_; }
    const PlayerState& predictedLocalPlayer() const { return predictedLocal_; }
    PlayerId localPlayerId() const { return localPlayerId_; }
    Tick lastAppliedSnapshotTick() const { return lastAppliedTick_; }
    const MockClientStatistics& stats() const { return stats_; }
    uint16_t lastSentInputSequence() const { return lastSentInputSequence_; }

    void onConnected(PlayerId localPlayerId, bool resumed) override;
    void onDisconnected(const std::string& reason) override;
    void onHostLost(const std::string& reason) override;
    void onRejected(RejectReason reason, const std::string& message) override;
    void onSnapshot(const uint8_t* data, size_t length) override;
    void onReliableMessage(PlayerId sender, ReliableChannel channel, GameMessageType type,
                           const uint8_t* payload, size_t payloadLength) override;

private:
    struct SnapshotAssembly {
        bool used = false;
        Tick tick = 0;
        uint8_t chunkCount = 0;
        uint8_t receivedChunks = 0;
        uint16_t totalLength = 0;
        uint32_t presentMask = 0;
        std::vector<uint8_t> bytes;
    };

    void resetReplication();
    void processSnapshotBytes(const std::vector<uint8_t>& bytes);
    void reconcilePrediction();
    const PlayerState* findLocalPlayer(const WorldSnapshot& snapshot) const;
    PlayerState* findLocalPlayer(WorldSnapshot& snapshot) const;

    ClientSession& session_;
    bool connected_ = false;
    PlayerId localPlayerId_ = kInvalidPlayer;
    Tick lastAppliedTick_ = 0;
    bool hasAuthoritative_ = false;
    WorldSnapshot authoritative_{};
    std::array<SnapshotAssembly, 4> assemblies_{};
    std::map<Tick, WorldSnapshot> snapshotHistory_{};
    std::deque<Tick> snapshotHistoryOrder_;
    bool pendingAck_ = false;
    bool requestFull_ = false;
    uint16_t nextInputSequence_ = 0;
    uint32_t nextActionSequence_ = 0;
    uint32_t clientTick_ = 0;
    std::deque<InputCommand> pendingInputs_;
    bool hasPrediction_ = false;
    PlayerState predictedLocal_{};
    uint16_t lastSentInputSequence_ = 0;
    MockClientStatistics stats_{};
};

}  // namespace mgrr::online
