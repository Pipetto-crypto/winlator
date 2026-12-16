#pragma once

#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <memory>
#include <cstdint>
#include <condition_variable>

struct OnCompleteParams {
    uint64_t presentId;
    std::vector<uint32_t> indexes;
    int clientFd;
};

class DisplayX;
        
struct OnCompleteContext {
    std::unordered_map<uint8_t, std::unique_ptr<OnCompleteParams>> requests;
    DisplayX *self;
};

class ContextQueue {
    private:
        std::unordered_set<OnCompleteContext *> contexts;
        std::mutex mutex;
        std::condition_variable cv;
        
    public:
        void insert(OnCompleteContext *);
        void remove(OnCompleteContext *);
        bool isEmpty();
        void waitPending();        
        
        ContextQueue() = default;
        ~ContextQueue() = default;
};
