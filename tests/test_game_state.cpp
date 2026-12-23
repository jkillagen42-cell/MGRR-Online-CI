#include "test_harness.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "mgrr/online/game_state.hpp"
#include "mgrr/online/mock_game.hpp"
#include "mgrr/online/protocol.hpp"
#include "mgrr/online/wire.hpp"

using namespace mgrr::online;

namespace {

WorldSnapshot makeBaseWorld() {
    WorldSnapshot world;
    world.tick = 100;
    world.playerCount = 2;
    world.players[0].playerId = 1;
    world.players[0].entityId = 1;
    world.players[0].characterId = 0;
    world.players[0].position = {1.0f, 0.0f, 2.0f};
    world.players[0].velocity = {0.5f, 0.0f, 0.0f};
    world.players[0].yaw = 0.25f;
    world.players[0].health = 100;
    world.players[0].animationState = 1;
    world.players[0].stateFlags = StateFlags::kAlive | StateFlags::kMoving;
    world.players[0].lastProcessedInputSequence = 12;
    world.players[0].lastProcessedActionSequence = 3;
    world.players[0].respawnTimer = 0.0f;

    world.players[1].playerId = 2;
    world.players[1].entityId = 2;
    world.players[1].characterId = 1;
    world.players[1].position = {-1.0f, 0.0f, 2.0f};
    world.players[1].velocity = {-0.5f, 0.0f, 0.0f};
    world.players[1].yaw = -0.25f;
    world.players[1].health = 90;
    world.players[1].animationState = 0;
    world.players[1].stateFlags = StateFlags::kAlive;
    world.players[1].lastProcessedInputSequence = 9;
    world.players[1].lastProcessedActionSequence = 1;
    world.players[1].respawnTimer = 0.0f;

    world.enemyCount = 1;
    world.enemies[0].entityId = 100;
    world.enemies[0].typeId = kEnemyTypeGrunt;
    world.enemies[0].targetPlayerId = 1;
    world.enemies[0].position = {0.0f, 0.0f, 8.0f};
    world.enemies[0].velocity = {0.0f, 0.0f, -1.0f};
    world.enemies[0].yaw = 3.14159f;
    world.enemies[0].health = 50;
    world.enemies[0].maxHealth = 50;
    world.enemies[0].aiState = 1;
    world.enemies[0].flags = EnemyFlags::kAlive;

    world.mission.missionId = 1;
    world.mission.checkpoint = 1;
    world.mission.objectiveMask = 1;
    world.mission.bossPhase = 1;
    world.mission.activeQte = 0;
    world.mission.completed = 0;
    world.mission.loading = 0;
    world.mission.timeScale = 1.0f;
    return world;
}

bool nearly(float a, float b, float epsilon = 0.001f) {
    return std::fabs(a - b) <= epsilon;
}

}  // namespace

TEST_CASE(game_state_full_delta_roundtrip_and_removals) {
    const WorldSnapshot base = makeBaseWorld();
    std::vector<uint8_t> fullBytes;
    REQUIRE(encodeSnapshot(base, nullptr, true, fullBytes));
    WorldSnapshot decoded;
    bool wasFull = false;
    REQUIRE(decodeSnapshot(fullBytes.data(), fullBytes.size(), nullptr, decoded, wasFull));
    CHECK(wasFull);
    CHECK_EQ(decoded.tick, base.tick);
    CHECK_EQ(decoded.playerCount, static_cast<uint8_t>(2));
    CHECK_EQ(decoded.enemyCount, static_cast<uint8_t>(1));
    CHECK(nearly(decoded.players[0].position.x, base.players[0].position.x));
    CHECK_EQ(decoded.players[0].lastProcessedInputSequence,
             base.players[0].lastProcessedInputSequence);
    CHECK_EQ(decoded.players[1].health, base.players[1].health);
    CHECK_EQ(decoded.enemies[0].health, base.enemies[0].health);
    CHECK_EQ(decoded.mission.bossPhase, base.mission.bossPhase);

    WorldSnapshot modified = base;
    modified.tick = 103;
    modified.players[0].position.x = 2.0f;
    modified.players[0].yaw = 0.5f;
    modified.players[0].lastProcessedInputSequence = 15;
    modified.players[0].lastProcessedActionSequence = 4;
    modified.players[1].health = 80;
    modified.players[1].stateFlags |= StateFlags::kBlocking;
    modified.enemies[0].position.z = 6.0f;
    modified.enemies[0].health = 25;
    modified.enemies[0].targetPlayerId = 2;
    modified.mission.bossPhase = 2;
    modified.mission.checkpoint = 2;
    modified.mission.objectiveMask = 3;
    modified.mission.timeScale = 0.25f;
    modified.enemyCount = 2;
    modified.enemies[1] = modified.enemies[0];
    modified.enemies[1].entityId = 101;
    modified.enemies[1].position = {3.0f, 0.0f, 7.0f};

    std::vector<uint8_t> deltaBytes;
    REQUIRE(encodeSnapshot(modified, &base, false, deltaBytes));
    CHECK(deltaBytes.size() < fullBytes.size());
    WorldSnapshot decodedDelta;
    wasFull = true;
    REQUIRE(decodeSnapshot(deltaBytes.data(), deltaBytes.size(), &base, decodedDelta, wasFull));
    CHECK(!wasFull);
    CHECK_EQ(decodedDelta.tick, modified.tick);
    CHECK_EQ(decodedDelta.playerCount, static_cast<uint8_t>(2));
    CHECK(nearly(decodedDelta.players[0].position.x, 2.0f));
    CHECK(nearly(decodedDelta.players[0].yaw, 0.5f));
    CHECK_EQ(decodedDelta.players[0].lastProcessedInputSequence, static_cast<uint16_t>(15));
    CHECK_EQ(decodedDelta.players[1].health, 80);
    CHECK((decodedDelta.players[1].stateFlags & StateFlags::kBlocking) != 0);
    CHECK_EQ(decodedDelta.enemyCount, static_cast<uint8_t>(2));
    CHECK_EQ(decodedDelta.enemies[0].health, 25);
    CHECK_EQ(decodedDelta.enemies[1].entityId, static_cast<EntityId>(101));
    CHECK(nearly(decodedDelta.mission.timeScale, 0.25f));
    CHECK_EQ(decodedDelta.mission.objectiveMask, static_cast<uint32_t>(3));

    WorldSnapshot removed = modified;
    removed.tick = 106;
    removed.playerCount = 1;
    removed.enemyCount = 1;
    std::vector<uint8_t> removalBytes;
    REQUIRE(encodeSnapshot(removed, &modified, false, removalBytes));
    WorldSnapshot decodedRemoved;
    REQUIRE(decodeSnapshot(removalBytes.data(), removalBytes.size(), &modified, decodedRemoved,
                           wasFull));
    CHECK(!wasFull);
    CHECK_EQ(decodedRemoved.playerCount, static_cast<uint8_t>(1));
    CHECK_EQ(decodedRemoved.players[0].playerId, static_cast<PlayerId>(1));
    CHECK_EQ(decodedRemoved.enemyCount, static_cast<uint8_t>(1));
    CHECK_EQ(decodedRemoved.enemies[0].entityId, static_cast<EntityId>(100));

    CHECK(!decodeSnapshot(deltaBytes.data(), deltaBytes.size(), nullptr, decodedDelta, wasFull));
    WorldSnapshot wrongBaseline = base;
    wrongBaseline.tick = 99;
    CHECK(!decodeSnapshot(deltaBytes.data(), deltaBytes.size(), &wrongBaseline, decodedDelta,
                          wasFull));
}

TEST_CASE(game_state_snapshot_bounds_and_chunk_scale) {
    WorldSnapshot world = makeBaseWorld();
    world.playerCount = kMaxPlayers;
    for (uint8_t i = 0; i < kMaxPlayers; ++i) {
        world.players[i] = world.players[0];
        world.players[i].playerId = static_cast<PlayerId>(i + 1);
        world.players[i].entityId = static_cast<EntityId>(i + 1);
        world.players[i].position.x = static_cast<float>(i) - 1.0f;
    }
    world.enemyCount = kMaxEnemies;
    for (uint8_t i = 0; i < kMaxEnemies; ++i) {
        world.enemies[i] = world.enemies[0];
        world.enemies[i].entityId = 1000u + i;
        world.enemies[i].position.x = static_cast<float>(i) - 10.0f;
        world.enemies[i].health = 50 - static_cast<int32_t>(i);
    }
    world.tick = 500;

    std::vector<uint8_t> bytes;
    REQUIRE(encodeSnapshot(world, nullptr, true, bytes));
    CHECK(bytes.size() > kMaxSnapshotChunkPayload);
    CHECK(bytes.size() <= kMaxSnapshotBytes);
    WorldSnapshot decoded;
    bool wasFull = false;
    REQUIRE(decodeSnapshot(bytes.data(), bytes.size(), nullptr, decoded, wasFull));
    CHECK_EQ(decoded.playerCount, kMaxPlayers);
    CHECK_EQ(decoded.enemyCount, kMaxEnemies);
    CHECK_EQ(decoded.enemies[kMaxEnemies - 1].entityId,
             static_cast<EntityId>(1000u + kMaxEnemies - 1));

    WorldSnapshot unchanged = world;
    unchanged.tick = 503;
    std::vector<uint8_t> delta;
    REQUIRE(encodeSnapshot(unchanged, &world, false, delta));
    CHECK(delta.size() < 100);
    WorldSnapshot deltaDecoded;
    REQUIRE(decodeSnapshot(delta.data(), delta.size(), &world, deltaDecoded, wasFull));
    CHECK(!wasFull);
    CHECK_EQ(deltaDecoded.tick, static_cast<Tick>(503));

    WorldSnapshot tooMany = world;
    tooMany.enemyCount = static_cast<uint8_t>(kMaxEnemies + 1);
    CHECK(!encodeSnapshot(tooMany, nullptr, true, bytes));

    std::vector<uint8_t> truncated(bytes.begin(), bytes.end() - 1);
    CHECK(!decodeSnapshot(truncated.data(), truncated.size(), nullptr, decoded, wasFull));
    CHECK(!decodeSnapshot(nullptr, 0, nullptr, decoded, wasFull));

    std::vector<uint8_t> malformed(16, 0);
    Writer writer(malformed.data(), malformed.size());
    writer.writeU32(1);
    writer.writeU32(0);
    writer.writeU8(1);
    writer.writeU8(0);
    writer.writeU16(0);
    writer.writeU8(0);
    writer.writeU8(0);
    writer.writeU8(1);
    writer.writeU32(1);
    writer.writeU16(0);
    writer.writeU8(0);
    CHECK(!decodeSnapshot(malformed.data(), malformed.size(), nullptr, decoded, wasFull));
}

TEST_CASE(game_state_interpolation_and_movement_bounds) {
    WorldSnapshot previous = makeBaseWorld();
    WorldSnapshot current = previous;
    current.tick = 103;
    current.players[0].position = {5.0f, 0.0f, 2.0f};
    current.players[0].velocity = {2.0f, 0.0f, 0.0f};
    current.players[0].yaw = 3.0f;
    previous.players[0].yaw = -3.0f;
    current.players[0].health = 40;
    current.enemies[0].position.z = 4.0f;
    current.enemies[0].health = 20;
    current.mission.bossPhase = 2;

    const WorldSnapshot middle = interpolateSnapshots(previous, current, 0.5f);
    CHECK(nearly(middle.players[0].position.x, 3.0f));
    CHECK(nearly(middle.players[0].velocity.x, 1.25f));
    CHECK(nearly(std::fabs(middle.players[0].yaw), 3.14159f, 0.01f));
    CHECK_EQ(middle.players[0].health, 40);
    CHECK(nearly(middle.enemies[0].position.z, 6.0f));
    CHECK_EQ(middle.enemies[0].health, 20);
    CHECK_EQ(middle.mission.bossPhase, static_cast<uint32_t>(2));

    const WorldSnapshot clampedLow = interpolateSnapshots(previous, current, -1.0f);
    CHECK(nearly(clampedLow.players[0].position.x, previous.players[0].position.x));
    const WorldSnapshot clampedHigh = interpolateSnapshots(previous, current, 2.0f);
    CHECK(nearly(clampedHigh.players[0].position.x, current.players[0].position.x));

    PlayerState player;
    player.playerId = 1;
    player.entityId = 1;
    player.stateFlags = StateFlags::kAlive;
    player.position = {27.0f, 0.0f, 27.0f};
    InputCommand input;
    input.moveX = 32767;
    input.moveY = 32767;
    applyPlayerMovement(player, input, 1.0f);
    CHECK(player.position.x <= kArenaHalfExtent);
    CHECK(player.position.z <= kArenaHalfExtent);
    CHECK(player.velocity.x > 0.0f);
    CHECK((player.stateFlags & StateFlags::kMoving) != 0);

    PlayerState dead;
    dead.stateFlags = 0;
    dead.position = {1.0f, 0.0f, 1.0f};
    applyPlayerMovement(dead, input, 1.0f);
    CHECK(nearly(dead.position.x, 1.0f));
    CHECK(nearly(dead.velocity.x, 0.0f));
    CHECK((dead.stateFlags & StateFlags::kMoving) == 0);
}
