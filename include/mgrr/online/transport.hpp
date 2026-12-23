#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "types.hpp"

namespace mgrr::online {

using ReceiveCallback =
    std::function<void(EndpointId source, const uint8_t* data, size_t length, Millis nowMs)>;

class ITransport {
public:
    virtual ~ITransport() = default;

    virtual bool start(uint16_t port) = 0;
    virtual void stop() = 0;
    virtual bool send(EndpointId destination, const uint8_t* data, size_t length, Millis nowMs) = 0;
    virtual EndpointId resolve(const std::string& host, uint16_t port, Millis nowMs) = 0;
    virtual void update(Millis nowMs) = 0;
    virtual std::string describe(EndpointId endpoint) const = 0;
    virtual void setReceiveCallback(ReceiveCallback callback) = 0;
    virtual std::string lastError() const { return {}; }
};

struct VirtualNetworkConditions {
    uint32_t latencyMs = 0;
    uint32_t jitterMs = 0;
    double loss = 0.0;
    double duplication = 0.0;
    bool enabled = true;
};

class VirtualNetwork {
public:
    explicit VirtualNetwork(uint64_t seed = 1);

    EndpointId addNode();
    std::unique_ptr<ITransport> makeTransport(EndpointId node);

    void setOnline(EndpointId node, bool online);
    bool isOnline(EndpointId node) const;
    void cutLink(EndpointId a, EndpointId b, bool severed);
    void setConditions(const VirtualNetworkConditions& conditions);
    const VirtualNetworkConditions& conditions() const { return conditions_; }

    bool sendFrom(EndpointId from, EndpointId to, const uint8_t* data, size_t length, Millis nowMs);
    bool injectPacket(EndpointId to, EndpointId from, const uint8_t* data, size_t length, Millis nowMs,
                      uint32_t extraDelayMs = 0);
    void setReceiveCallback(EndpointId node, ReceiveCallback callback);
    void update(Millis nowMs);

    size_t pendingEvents() const { return eventHeap_.size(); }
    size_t deliveredPackets() const { return deliveredPackets_; }
    size_t droppedPackets() const { return droppedPackets_; }
    size_t duplicatedPackets() const { return duplicatedPackets_; }
    size_t queueOverflowDrops() const { return queueOverflowDrops_; }
    void resetStatistics();

private:
    struct Event {
        Millis deliverAt = 0;
        uint64_t order = 0;
        EndpointId from = 0;
        EndpointId to = 0;
        std::vector<uint8_t> bytes;
    };

    struct EventCompare {
        bool operator()(const Event& a, const Event& b) const {
            if (a.deliverAt != b.deliverAt) {
                return a.deliverAt > b.deliverAt;
            }
            return a.order > b.order;
        }
    };

    struct Node {
        bool online = true;
        ReceiveCallback callback;
    };

    bool linkAvailable(EndpointId from, EndpointId to) const;
    void schedule(EndpointId from, EndpointId to, const uint8_t* data, size_t length,
                  Millis deliverAt);
    static uint64_t linkKey(EndpointId a, EndpointId b) {
        return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
    }

    std::vector<Node> nodes_;
    std::set<uint64_t> severedLinks_;
    std::priority_queue<Event, std::vector<Event>, EventCompare> eventHeap_;
    VirtualNetworkConditions conditions_;
    uint64_t rngState_ = 0;
    uint64_t nextOrder_ = 0;
    static constexpr size_t kMaxPendingEvents = 250000;
    size_t deliveredPackets_ = 0;
    size_t droppedPackets_ = 0;
    size_t duplicatedPackets_ = 0;
    size_t queueOverflowDrops_ = 0;

    uint64_t nextRandom();
    double nextUnit();
};

class UdpTransport : public ITransport {
public:
    UdpTransport();
    ~UdpTransport() override;

    bool start(uint16_t port) override;
    void stop() override;
    bool send(EndpointId destination, const uint8_t* data, size_t length, Millis nowMs) override;
    EndpointId resolve(const std::string& host, uint16_t port, Millis nowMs) override;
    void update(Millis nowMs) override;
    std::string describe(EndpointId endpoint) const override;
    void setReceiveCallback(ReceiveCallback callback) override;
    std::string lastError() const override { return lastError_; }

    uint16_t boundPort() const { return boundPort_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    uint16_t boundPort_ = 0;
    std::string lastError_;
};

}  // namespace mgrr::online
