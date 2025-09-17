#ifndef JOB_QUEUE_H
#define JOB_QUEUE_H

#include "common.h"
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>

namespace stt {

class JobQueue {
public:
    JobQueue(size_t num_workers = 1);
    ~JobQueue();

    void start();
    void stop();
    void add_job(const TranscriptionJob& job);
    void set_job_processor(std::function<void(TranscriptionJob)> processor);
    size_t get_queue_size() const;
    bool is_running() const;

private:
    std::queue<TranscriptionJob> queue_;
    mutable std::mutex queue_mutex_;
    std::condition_variable cv_;
    std::vector<std::thread> workers_;
    std::atomic<bool> running_;
    size_t num_workers_;
    std::function<void(TranscriptionJob)> job_processor_;

    void worker_thread();
};

}

#endif