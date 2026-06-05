#pragma once

#include <deque>
#include <mutex>
#include <condition_variable>
#include <cstddef>
#include <utility>

namespace hpb {

/**
 * Thread-safe bounded queue with **drop-oldest** semantics: when full, pushing
 * discards the oldest item so the pipeline never builds a backlog (latency stays
 * low). pop() blocks until an item is available or the queue is stopped.
 */
template <class T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity = 2) : m_capacity(capacity) {}

    void push(T value)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            while (m_queue.size() >= m_capacity)
                m_queue.pop_front();          // drop oldest
            m_queue.push_back(std::move(value));
        }
        m_cv.notify_one();
    }

    /// Blocking pop. Returns false when stopped and empty.
    bool pop(T& out)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait(lock, [this] { return m_stop || !m_queue.empty(); });
        if (m_queue.empty())
            return false;
        out = std::move(m_queue.front());
        m_queue.pop_front();
        return true;
    }

    /// Non-blocking: take the newest item and discard the rest. False if empty.
    bool tryPopLatest(T& out)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_queue.empty())
            return false;
        out = std::move(m_queue.back());
        m_queue.clear();
        return true;
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_cv.notify_all();
    }

    void reset()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = false;
        m_queue.clear();
    }

    std::size_t size()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size();
    }

private:
    std::deque<T>           m_queue;
    std::mutex              m_mutex;
    std::condition_variable m_cv;
    std::size_t             m_capacity;
    bool                    m_stop = false;
};

} // namespace hpb
