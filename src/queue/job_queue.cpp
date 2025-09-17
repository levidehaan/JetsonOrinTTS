#include "job_queue.h"
#include <iostream>

namespace stt {

JobQueue::JobQueue(size_t num_workers)
    : num_workers_(num_workers), running_(false) {}

JobQueue::~JobQueue() {
    stop();
}

void JobQueue::start() {
    if (running_) return;

    running_ = true;
    for (size_t i = 0; i < num_workers_; ++i) {
        workers_.emplace_back(&JobQueue::worker_thread, this);
    }

    std::cout << "Job queue started with " << num_workers_ << " worker(s)" << std::endl;
}

void JobQueue::stop() {
    if (!running_) return;

    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        running_ = false;
    }
    cv_.notify_all();

    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();

    std::cout << "Job queue stopped" << std::endl;
}

void JobQueue::add_job(const TranscriptionJob& job) {
    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        queue_.push(job);
    }
    cv_.notify_one();
    std::cout << "Job " << job.job_id << " added to queue" << std::endl;
}

void JobQueue::set_job_processor(std::function<void(TranscriptionJob)> processor) {
    job_processor_ = processor;
}

size_t JobQueue::get_queue_size() const {
    std::unique_lock<std::mutex> lock(queue_mutex_);
    return queue_.size();
}

bool JobQueue::is_running() const {
    return running_;
}

void JobQueue::worker_thread() {
    while (running_) {
        TranscriptionJob job;
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            cv_.wait(lock, [this] { return !queue_.empty() || !running_; });

            if (!running_) break;

            if (!queue_.empty()) {
                job = queue_.front();
                queue_.pop();
            } else {
                continue;
            }
        }

        if (job_processor_) {
            try {
                std::cout << "Processing job: " << job.job_id << std::endl;
                job_processor_(job);
            } catch (const std::exception& e) {
                std::cerr << "Error processing job " << job.job_id << ": " << e.what() << std::endl;
            }
        }
    }
}

}