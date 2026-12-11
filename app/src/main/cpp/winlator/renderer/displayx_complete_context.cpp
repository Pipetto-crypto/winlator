#include "displayx_complete_context.hpp"

#include "displayx.hpp"

void ContextQueue::insert(OnCompleteContext *completeContext) {
    std::lock_guard<std::mutex> lock(mutex);
    contexts.insert(completeContext);
}

void ContextQueue::remove(OnCompleteContext *completeContext) {
    {
        std::lock_guard<std::mutex> lock(mutex);
        contexts.erase(completeContext);
    }
    
    cv.notify_all();
}

void ContextQueue::waitPending() {
    auto lock = std::unique_lock<std::mutex>(mutex);
    cv.wait(lock, [&] { return contexts.empty(); });
}

bool ContextQueue::isEmpty() {
    std::lock_guard<std::mutex> lock(mutex);
    return contexts.empty();
}