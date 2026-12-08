// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>

namespace adv {

/**
 * Lock-free ring of samples between one writer thread (the audio callback)
 * and one reader thread (the encoder). No allocation, no locks: safe on a
 * real-time audio thread. When full, new samples are dropped.
 */
template<std::size_t N>
class SpscRing {
    static_assert((N & (N - 1)) == 0, "N must be a power of two");

public:
    std::size_t write(const float *data, std::size_t count)
    {
        const std::size_t head = m_head.load(std::memory_order_relaxed);
        const std::size_t tail = m_tail.load(std::memory_order_acquire);
        const std::size_t n = std::min(count, N - (head - tail));
        for (std::size_t i = 0; i < n; ++i)
            m_buf[(head + i) & (N - 1)] = data[i];
        m_head.store(head + n, std::memory_order_release);
        return n;
    }

    std::size_t read(float *out, std::size_t count)
    {
        const std::size_t tail = m_tail.load(std::memory_order_relaxed);
        const std::size_t head = m_head.load(std::memory_order_acquire);
        const std::size_t n = std::min(count, head - tail);
        for (std::size_t i = 0; i < n; ++i)
            out[i] = m_buf[(tail + i) & (N - 1)];
        m_tail.store(tail + n, std::memory_order_release);
        return n;
    }

    [[nodiscard]] std::size_t available() const
    {
        return m_head.load(std::memory_order_acquire) - m_tail.load(std::memory_order_acquire);
    }

    /** Reader side only. */
    void clear() { m_tail.store(m_head.load(std::memory_order_acquire), std::memory_order_release); }

private:
    std::array<float, N> m_buf{};
    std::atomic<std::size_t> m_head{0};
    std::atomic<std::size_t> m_tail{0};
};

} // namespace adv
