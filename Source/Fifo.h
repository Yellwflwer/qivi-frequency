#pragma once

#include <array>
#include <atomic>
#include <cstddef>

/**
 * Lock-free Single-Producer Single-Consumer (SPSC) Ring Buffer.
 *
 * - Zero heap allocation (fixed contiguous storage).
 * - Explicit acquire/release memory ordering verified for x86_64 and ARM64 (Apple Silicon).
 * - 128-byte cache-line alignment separates producer/consumer atomic indices to eliminate
 *   false sharing on both x86_64 (64B) and Apple Silicon M-series (128B) architectures.
 */
template <typename BlockType, size_t Capacity = 32>
class SPSCQueue
{
    static_assert(Capacity >= 2, "SPSCQueue Capacity must be at least 2");
    static constexpr size_t StorageSize = Capacity + 1;

public:
    SPSCQueue() noexcept = default;

    bool push(const BlockType& item) noexcept
    {
        const size_t currentWrite = writeIndex.load(std::memory_order_relaxed);
        const size_t nextWrite = increment(currentWrite);

        if (nextWrite == readIndex.load(std::memory_order_acquire))
            return false; // Queue is full

        buffer[currentWrite] = item;
        writeIndex.store(nextWrite, std::memory_order_release);
        return true;
    }

    bool pop(BlockType& item) noexcept
    {
        const size_t currentRead = readIndex.load(std::memory_order_relaxed);

        if (currentRead == writeIndex.load(std::memory_order_acquire))
            return false; // Queue is empty

        item = buffer[currentRead];
        readIndex.store(increment(currentRead), std::memory_order_release);
        return true;
    }

    int getNumAvailableForReading() const noexcept
    {
        const size_t w = writeIndex.load(std::memory_order_acquire);
        const size_t r = readIndex.load(std::memory_order_acquire);
        return static_cast<int>((w >= r) ? (w - r) : (StorageSize - r + w));
    }

    void reset() noexcept
    {
        readIndex.store(0, std::memory_order_release);
        writeIndex.store(0, std::memory_order_release);
    }

private:
    static constexpr size_t increment(size_t idx) noexcept
    {
        return (idx + 1 == StorageSize) ? 0 : (idx + 1);
    }

    alignas(128) std::atomic<size_t> writeIndex { 0 };
    alignas(128) std::atomic<size_t> readIndex { 0 };
    alignas(64)  std::array<BlockType, StorageSize> buffer {};
};
