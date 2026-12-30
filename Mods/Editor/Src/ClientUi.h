#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

struct ClientBricks {
    std::string ClientName;
    std::unordered_set<uint64_t> Bricks;
    bool SavesSpawnedAssets = false;
};

struct ClientConfirmation {
    std::string ClientId;
    std::string ClientName;
    int64_t MessageId;
    std::string Message;
};

struct ClientMessage {
    std::string ClientName;
    std::string Text;
    bool IsError = false;
};
