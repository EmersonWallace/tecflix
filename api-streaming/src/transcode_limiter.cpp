#include "transcode_limiter.hpp"

namespace tecflix::streaming {

TranscodeLimiter::TranscodeLimiter(std::size_t maxRunning, std::size_t maxWaiting)
    : maxRunning_(maxRunning == 0 ? 1 : maxRunning), maxWaiting_(maxWaiting) {}

TranscodeLimiter::Permit::~Permit() {
    if (owner_ != nullptr) owner_->release();
}

std::optional<TranscodeLimiter::Permit> TranscodeLimiter::acquire() {
    std::unique_lock<std::mutex> lock(mutex_);
    if (running_ >= maxRunning_) {
        if (waiting_ >= maxWaiting_) return std::nullopt;  // cola llena: se rechaza de inmediato
        ++waiting_;
        available_.wait(lock, [this] { return running_ < maxRunning_; });
        --waiting_;
    }
    ++running_;
    return Permit(this);
}

void TranscodeLimiter::release() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        --running_;
    }
    available_.notify_one();
}

std::size_t TranscodeLimiter::running() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_;
}

std::size_t TranscodeLimiter::waiting() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return waiting_;
}

}  // namespace tecflix::streaming
