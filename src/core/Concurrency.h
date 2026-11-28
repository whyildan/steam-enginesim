#pragma once
// Lock-free primitives used between the audio thread (producer: simulation)
// and the UI thread (consumer: rendering). The audio thread never blocks.

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>

namespace steam {

// Single-producer / single-consumer triple buffer for "latest value" state.
template <typename T>
class TripleBuffer {
public:
    // Producer: obtain the back buffer, fill it, then publish().
    T& back() { return buffers_[backIdx_]; }
    void publish() {
        // swap back with the "middle" slot, mark it fresh
        int prev = middle_.exchange(backIdx_ | kFreshBit, std::memory_order_acq_rel);
        backIdx_ = prev & kIndexMask;
    }
    // Consumer: returns true if a new value was fetched into front().
    bool update() {
        if (!(middle_.load(std::memory_order_relaxed) & kFreshBit)) return false;
        int prev = middle_.exchange(frontIdx_, std::memory_order_acq_rel);
        frontIdx_ = prev & kIndexMask;
        return true;
    }
    const T& front() const { return buffers_[frontIdx_]; }

private:
    static constexpr int kFreshBit = 4;
    static constexpr int kIndexMask = 3;
    std::array<T, 3> buffers_{};
    int backIdx_ = 0;
    int frontIdx_ = 1;
    std::atomic<int> middle_{2};
};

// Single-producer / single-consumer ring of POD samples (telemetry stream).
template <typename T, size_t N>
class SpscRing {
    static_assert((N & (N - 1)) == 0, "N must be a power of two");
public:
    bool push(const T& v) {
        size_t w = write_.load(std::memory_order_relaxed);
        size_t r = read_.load(std::memory_order_acquire);
        if (w - r >= N) return false; // full: drop
        data_[w & (N - 1)] = v;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }
    std::optional<T> pop() {
        size_t r = read_.load(std::memory_order_relaxed);
        size_t w = write_.load(std::memory_order_acquire);
        if (r == w) return std::nullopt;
        T v = data_[r & (N - 1)];
        read_.store(r + 1, std::memory_order_release);
        return v;
    }
private:
    std::array<T, N> data_{};
    std::atomic<size_t> write_{0};
    std::atomic<size_t> read_{0};
};

} // namespace steam
