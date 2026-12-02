// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QRandomGenerator>

#include <algorithm>

namespace adv {

/**
 * Reconnect delays: doubling from `initial` up to `max`, each with ±20%
 * jitter so many clients do not retry in lockstep. reset() after a
 * successful connection.
 */
class Backoff {
public:
    Backoff(int initialMs = 1000, int maxMs = 10000) : m_initial(initialMs), m_max(maxMs) {}

    void configure(int initialMs, int maxMs)
    {
        m_initial = initialMs;
        m_max = std::max(initialMs, maxMs);
        reset();
    }
    void reset() { m_attempt = 0; }

    [[nodiscard]] int next()
    {
        const int base = std::min(m_max, m_initial << std::min(m_attempt, 16));
        ++m_attempt;
        const int jitter = base / 5;
        return std::max(1, base - jitter + int(QRandomGenerator::global()->bounded(2 * jitter + 1)));
    }

private:
    int m_initial;
    int m_max;
    int m_attempt = 0;
};

} // namespace adv
