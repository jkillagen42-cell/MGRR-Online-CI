#include "mgrr/online/transport.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace mgrr::online {

VirtualNetwork::VirtualNetwork(uint64_t seed)
    : rngState_(seed == 0 ? 0x9E3779B97F4A7C15ull : seed) {}

uint64_t VirtualNetwork::nextRandom() {
    uint64_t x = rngState_;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rngState_ = x;
    return x * 2685821657736338717ull;
}

double VirtualNetwork::nextUnit() {
    return static_cast<double>(nextRandom() >> 11) * (1.0 / 9007199254740992.0);
}

EndpointId VirtualNetwork::addNode() {
    nodes_.push_back(Node{});
    return static_cast<EndpointId>(nodes_.size());
}

void VirtualNetwork::setOnline(EndpointId node, bool online) {
    if (node >= 1 && node <= nodes_.size()) {
        nodes_[node - 1].online = online;
    }
}

bool VirtualNetwork::isOnline(EndpointId node) const {
    return node >= 1 && node <= nodes_.size() && nodes_[node - 1].online;
}

void VirtualNetwork::cutLink(EndpointId a, EndpointId b, bool severed) {
    severedLinks_.erase(linkKey(a, b));
    severedLinks_.erase(linkKey(b, a));
    if (severed) {
        severedLinks_.insert(linkKey(a, b));
        severedLinks_.insert(linkKey(b, a));
    }
}

void VirtualNetwork::setConditions(const VirtualNetworkConditions& conditions) {
    conditions_ = conditions;
    conditions_.loss = std::clamp(conditions_.loss, 0.0, 1.0);
    conditions_.duplication = std::clamp(conditions_.duplication, 0.0, 1.0);
}

bool VirtualNetwork::linkAvailable(EndpointId from, EndpointId to) const {
    return isOnline(from) && isOnline(to) && severedLinks_.count(linkKey(from, to)) == 0;
}

void VirtualNetwork::schedule(EndpointId from, EndpointId to, const uint8_t* data, size_t length,
                              Millis deliverAt) {
    if (length > std::numeric_limits<uint16_t>::max()) {
        ++droppedPackets_;
        return;
    }
    if (eventHeap_.size() >= kMaxPendingEvents) {
        ++queueOverflowDrops_;
        return;
    }
    Event event;
    event.deliverAt = deliverAt;
    event.order = nextOrder_++;
    event.from = from;
    event.to = to;
    event.bytes.assign(data, data + length);
    eventHeap_.push(std::move(event));
}

bool VirtualNetwork::sendFrom(EndpointId from, EndpointId to, const uint8_t* data, size_t length,
                              Millis nowMs) {
    if (data == nullptr || length == 0 || !linkAvailable(from, to)) {
        ++droppedPackets_;
        return false;
    }
    if (!conditions_.enabled) {
        return true;
    }
    if (conditions_.loss > 0.0 && nextUnit() < conditions_.loss) {
        ++droppedPackets_;
        return true;
    }

    uint32_t delay = conditions_.latencyMs;
    if (conditions_.jitterMs != 0) {
        delay += static_cast<uint32_t>(nextRandom() % (static_cast<uint64_t>(conditions_.jitterMs) + 1));
    }
    schedule(from, to, data, length, nowMs + delay);

    if (conditions_.duplication > 0.0 && nextUnit() < conditions_.duplication) {
        if (eventHeap_.size() < kMaxPendingEvents) {
            const uint32_t duplicateDelay = delay + 1u + static_cast<uint32_t>(nextRandom() % 24u);
            schedule(from, to, data, length, nowMs + duplicateDelay);
            ++duplicatedPackets_;
        }
    }
    return true;
}

bool VirtualNetwork::injectPacket(EndpointId to, EndpointId from, const uint8_t* data, size_t length,
                                  Millis nowMs, uint32_t extraDelayMs) {
    if (data == nullptr || length == 0 || !linkAvailable(from, to)) {
        return false;
    }
    schedule(from, to, data, length, nowMs + extraDelayMs);
    return true;
}

void VirtualNetwork::setReceiveCallback(EndpointId node, ReceiveCallback callback) {
    if (node >= 1 && node <= nodes_.size()) {
        nodes_[node - 1].callback = std::move(callback);
    }
}

void VirtualNetwork::update(Millis nowMs) {
    while (!eventHeap_.empty() && eventHeap_.top().deliverAt <= nowMs) {
        Event event = eventHeap_.top();
        eventHeap_.pop();
        if (!linkAvailable(event.from, event.to) || nodes_[event.to - 1].callback == nullptr) {
            ++droppedPackets_;
            continue;
        }
        ++deliveredPackets_;
        nodes_[event.to - 1].callback(event.from, event.bytes.data(), event.bytes.size(), nowMs);
    }
}

void VirtualNetwork::resetStatistics() {
    deliveredPackets_ = 0;
    droppedPackets_ = 0;
    duplicatedPackets_ = 0;
    queueOverflowDrops_ = 0;
}

namespace {

class VirtualTransport final : public ITransport {
public:
    VirtualTransport(VirtualNetwork& network, EndpointId node) : network_(network), node_(node) {}
    ~VirtualTransport() override { network_.setReceiveCallback(node_, nullptr); }

    bool start(uint16_t) override { return true; }
    void stop() override {
        callback_ = nullptr;
        network_.setReceiveCallback(node_, nullptr);
    }

    bool send(EndpointId destination, const uint8_t* data, size_t length, Millis nowMs) override {
        return network_.sendFrom(node_, destination, data, length, nowMs);
    }

    EndpointId resolve(const std::string& host, uint16_t port, Millis) override {
        (void)port;
        if (host.empty()) {
            return kInvalidEndpoint;
        }
        try {
            size_t consumed = 0;
            const auto value = std::stoul(host, &consumed, 10);
            if (consumed != host.size() || value == 0 ||
                value > std::numeric_limits<EndpointId>::max()) {
                return kInvalidEndpoint;
            }
            return static_cast<EndpointId>(value);
        } catch (...) {
            return kInvalidEndpoint;
        }
    }

    void update(Millis nowMs) override { network_.update(nowMs); }

    std::string describe(EndpointId endpoint) const override {
        std::ostringstream stream;
        stream << "virtual:" << endpoint;
        return stream.str();
    }

    void setReceiveCallback(ReceiveCallback callback) override {
        callback_ = std::move(callback);
        network_.setReceiveCallback(node_, [this](EndpointId source, const uint8_t* data,
                                                  size_t length, Millis nowMs) {
            if (callback_) {
                callback_(source, data, length, nowMs);
            }
        });
    }

private:
    VirtualNetwork& network_;
    EndpointId node_;
    ReceiveCallback callback_;
};

}  // namespace

std::unique_ptr<ITransport> VirtualNetwork::makeTransport(EndpointId node) {
    return std::make_unique<VirtualTransport>(*this, node);
}

struct UdpTransport::Impl {
    intptr_t socket = -1;
    bool wsaStarted = false;
    bool nonBlocking = false;
    ReceiveCallback callback;
    std::unordered_map<EndpointId, sockaddr_storage> endpoints;
    std::unordered_map<std::string, EndpointId> endpointIds;
    std::vector<uint8_t> receiveBuffer;

    static intptr_t invalidSocket() { return static_cast<intptr_t>(-1); }

    static std::string endpointKey(const sockaddr_in& address) {
        std::string key;
        key.resize(6);
        std::memcpy(key.data(), &address.sin_addr, 4);
        std::memcpy(key.data() + 4, &address.sin_port, 2);
        return key;
    }

    static EndpointId hashKey(const std::string& key) {
        uint32_t hash = 2166136261u;
        for (unsigned char byte : key) {
            hash ^= byte;
            hash *= 16777619u;
        }
        return hash == 0 ? 1u : hash;
    }

    EndpointId rememberEndpoint(const sockaddr_in& address) {
        const std::string key = endpointKey(address);
        const auto existing = endpointIds.find(key);
        if (existing != endpointIds.end()) {
            return existing->second;
        }
        EndpointId id = hashKey(key);
        while (id == kInvalidEndpoint || endpoints.count(id) != 0) {
            ++id;
            if (id == kInvalidEndpoint) {
                id = 1;
            }
        }
        sockaddr_storage storage{};
        std::memcpy(&storage, &address, sizeof(address));
        endpoints[id] = storage;
        endpointIds[key] = id;
        return id;
    }
};

UdpTransport::UdpTransport() : impl_(std::make_unique<Impl>()) {
    impl_->receiveBuffer.resize(65535);
}

UdpTransport::~UdpTransport() { stop(); }

bool UdpTransport::start(uint16_t port) {
    if (impl_->socket != Impl::invalidSocket()) {
        return true;
    }
    lastError_.clear();
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        lastError_ = "WSAStartup failed";
        return false;
    }
    impl_->wsaStarted = true;
    const SOCKET raw = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (raw == INVALID_SOCKET) {
        lastError_ = "socket() failed";
        stop();
        return false;
    }
    impl_->socket = static_cast<intptr_t>(raw);
#else
    const int raw = socket(AF_INET, SOCK_DGRAM, 0);
    if (raw < 0) {
        lastError_ = std::strerror(errno);
        return false;
    }
    impl_->socket = static_cast<intptr_t>(raw);
#endif
    int reuse = 1;
#ifdef _WIN32
    setsockopt(static_cast<SOCKET>(impl_->socket), SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    u_long enabled = 1;
    if (ioctlsocket(static_cast<SOCKET>(impl_->socket), FIONBIO, &enabled) != 0) {
        lastError_ = "ioctlsocket(FIONBIO) failed";
        stop();
        return false;
    }
#else
    setsockopt(static_cast<int>(impl_->socket), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    const int flags = fcntl(static_cast<int>(impl_->socket), F_GETFL, 0);
    if (flags < 0 || fcntl(static_cast<int>(impl_->socket), F_SETFL, flags | O_NONBLOCK) < 0) {
        lastError_ = std::strerror(errno);
        stop();
        return false;
    }
#endif
    impl_->nonBlocking = true;

    sockaddr_in bindAddress{};
    bindAddress.sin_family = AF_INET;
    bindAddress.sin_addr.s_addr = htonl(INADDR_ANY);
    bindAddress.sin_port = htons(port);
#ifdef _WIN32
    if (bind(static_cast<SOCKET>(impl_->socket), reinterpret_cast<const sockaddr*>(&bindAddress),
             sizeof(bindAddress)) != 0) {
        lastError_ = "bind() failed";
        stop();
        return false;
    }
#else
    if (bind(static_cast<int>(impl_->socket), reinterpret_cast<const sockaddr*>(&bindAddress),
             sizeof(bindAddress)) != 0) {
        lastError_ = std::strerror(errno);
        stop();
        return false;
    }
#endif
    sockaddr_in actual{};
#ifdef _WIN32
    int actualLength = sizeof(actual);
    if (getsockname(static_cast<SOCKET>(impl_->socket), reinterpret_cast<sockaddr*>(&actual),
                    &actualLength) != 0) {
#else
    socklen_t actualLength = sizeof(actual);
    if (getsockname(static_cast<int>(impl_->socket), reinterpret_cast<sockaddr*>(&actual),
                    &actualLength) != 0) {
#endif
        lastError_ = "getsockname() failed";
        stop();
        return false;
    }
    boundPort_ = ntohs(actual.sin_port);
    return true;
}

void UdpTransport::stop() {
    if (impl_->socket != Impl::invalidSocket()) {
#ifdef _WIN32
        closesocket(static_cast<SOCKET>(impl_->socket));
#else
        close(static_cast<int>(impl_->socket));
#endif
        impl_->socket = Impl::invalidSocket();
    }
#ifdef _WIN32
    if (impl_->wsaStarted) {
        WSACleanup();
        impl_->wsaStarted = false;
    }
#endif
    impl_->endpoints.clear();
    impl_->endpointIds.clear();
    boundPort_ = 0;
}

EndpointId UdpTransport::resolve(const std::string& host, uint16_t port, Millis) {
    lastError_.clear();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    addrinfo* result = nullptr;
    const std::string lookup = host.empty() ? "127.0.0.1" : host;
    const std::string service = std::to_string(port);
    const int status = getaddrinfo(lookup.c_str(), service.c_str(), &hints, &result);
    if (status != 0 || result == nullptr) {
#ifdef _WIN32
        lastError_ = "getaddrinfo() failed";
#else
        lastError_ = gai_strerror(status);
#endif
        return kInvalidEndpoint;
    }
    sockaddr_in address{};
    std::memcpy(&address, result->ai_addr, sizeof(address));
    freeaddrinfo(result);
    return impl_->rememberEndpoint(address);
}

bool UdpTransport::send(EndpointId destination, const uint8_t* data, size_t length, Millis) {
    if (impl_->socket == Impl::invalidSocket()) {
        lastError_ = "transport is not started";
        return false;
    }
    const auto found = impl_->endpoints.find(destination);
    if (found == impl_->endpoints.end()) {
        lastError_ = "unknown endpoint";
        return false;
    }
    const sockaddr_in address{};
    (void)address;
    const auto* target = reinterpret_cast<const sockaddr*>(&found->second);
    const int targetLength = static_cast<int>(sizeof(sockaddr_in));
#ifdef _WIN32
    const int sent = sendto(static_cast<SOCKET>(impl_->socket),
                            reinterpret_cast<const char*>(data), static_cast<int>(length), 0,
                            target, targetLength);
    if (sent < 0 || static_cast<size_t>(sent) != length) {
        lastError_ = "sendto() failed";
        return false;
    }
#else
    const ssize_t sent = sendto(static_cast<int>(impl_->socket), data, length, 0, target,
                                static_cast<socklen_t>(targetLength));
    if (sent < 0 || static_cast<size_t>(sent) != length) {
        lastError_ = std::strerror(errno);
        return false;
    }
#endif
    return true;
}

void UdpTransport::update(Millis nowMs) {
    if (impl_->socket == Impl::invalidSocket()) {
        return;
    }
    for (int iteration = 0; iteration < 256; ++iteration) {
        sockaddr_in source{};
#ifdef _WIN32
        int sourceLength = sizeof(source);
        const int received =
            recvfrom(static_cast<SOCKET>(impl_->socket),
                     reinterpret_cast<char*>(impl_->receiveBuffer.data()),
                     static_cast<int>(impl_->receiveBuffer.size()), 0,
                     reinterpret_cast<sockaddr*>(&source), &sourceLength);
        if (received < 0) {
            const int error = WSAGetLastError();
            if (error != WSAEWOULDBLOCK) {
                lastError_ = "recvfrom() failed";
            }
            break;
        }
#else
        socklen_t sourceLength = sizeof(source);
        const ssize_t received =
            recvfrom(static_cast<int>(impl_->socket), impl_->receiveBuffer.data(),
                     impl_->receiveBuffer.size(), 0, reinterpret_cast<sockaddr*>(&source),
                     &sourceLength);
        if (received < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                lastError_ = std::strerror(errno);
            }
            break;
        }
#endif
        const EndpointId sourceId = impl_->rememberEndpoint(source);
        if (impl_->callback) {
            impl_->callback(sourceId, impl_->receiveBuffer.data(),
                            static_cast<size_t>(received), nowMs);
        }
    }
}

std::string UdpTransport::describe(EndpointId endpoint) const {
    const auto found = impl_->endpoints.find(endpoint);
    if (found == impl_->endpoints.end()) {
        return "udp:unknown";
    }
    sockaddr_in address{};
    std::memcpy(&address, &found->second, sizeof(address));
    char buffer[INET_ADDRSTRLEN]{};
    if (inet_ntop(AF_INET, &address.sin_addr, buffer, sizeof(buffer)) == nullptr) {
        return "udp:unknown";
    }
    std::ostringstream stream;
    stream << "udp:" << buffer << ":" << ntohs(address.sin_port);
    return stream.str();
}

void UdpTransport::setReceiveCallback(ReceiveCallback callback) {
    impl_->callback = std::move(callback);
}

}  // namespace mgrr::online
