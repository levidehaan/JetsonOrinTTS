#include "http_server.h"
#include "db_manager.h"
#include "job_queue.h"
#include "transcriber_wrapper.h"
#include <iostream>
#include <memory>
#include <chrono>
#include <csignal>
#include <atomic>

std::atomic<bool> shutdown_requested(false);

void signal_handler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        std::cout << "\nShutdown signal received..." << std::endl;
        shutdown_requested = true;
    }
}

void process_job(std::shared_ptr<stt::DatabaseManager> db_manager,
                 std::shared_ptr<stt::TranscriberWrapper> transcriber,
                 stt::TranscriptionJob job) {
    auto start_time = std::chrono::high_resolution_clock::now();

    db_manager->update_job_status(job.job_id, stt::JobStatus::PROCESSING);

    try {
        auto result = transcriber->transcribe(job.file_path);

        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        double processing_time = duration.count() / 1000.0;

        if (!result.text.empty()) {
            db_manager->update_job_result(job.job_id, result, processing_time);
            std::cout << "Job " << job.job_id << " completed in " << processing_time << " seconds" << std::endl;
        } else {
            db_manager->update_job_error(job.job_id, "Transcription produced empty result");
            std::cerr << "Job " << job.job_id << " failed: empty transcription" << std::endl;
        }
    } catch (const std::exception& e) {
        db_manager->update_job_error(job.job_id, e.what());
        std::cerr << "Job " << job.job_id << " failed: " << e.what() << std::endl;
    }
}

int main(int argc, char* argv[]) {
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    int port = 8080;
    if (argc > 1) {
        port = std::atoi(argv[1]);
    }

    std::cout << "Initializing STT Service..." << std::endl;

    auto db_manager = std::make_shared<stt::DatabaseManager>("stt_jobs.db");
    if (!db_manager->initialize()) {
        std::cerr << "Failed to initialize database" << std::endl;
        return 1;
    }
    std::cout << "Database initialized" << std::endl;

    auto transcriber = std::make_shared<stt::TranscriberWrapper>("base");
    if (!transcriber->initialize()) {
        std::cerr << "Failed to initialize transcriber" << std::endl;
        return 1;
    }
    std::cout << "Transcriber initialized" << std::endl;

    auto job_queue = std::make_shared<stt::JobQueue>(1);
    job_queue->set_job_processor(
        [db_manager, transcriber](stt::TranscriptionJob job) {
            process_job(db_manager, transcriber, job);
        }
    );
    job_queue->start();

    auto pending_jobs = db_manager->get_pending_jobs();
    for (const auto& job : pending_jobs) {
        job_queue->add_job(job);
    }
    std::cout << "Loaded " << pending_jobs.size() << " pending jobs" << std::endl;

    auto server = std::make_shared<stt::HttpServer>(port, db_manager, job_queue);

    std::thread server_thread([server]() {
        server->start();
    });

    std::thread cleanup_thread([db_manager]() {
        while (!shutdown_requested) {
            std::this_thread::sleep_for(std::chrono::hours(24));
            db_manager->cleanup_old_jobs(7);
        }
    });

    std::cout << "STT Service is running on port " << port << std::endl;
    std::cout << "Endpoints:" << std::endl;
    std::cout << "  POST /upload - Upload audio file for transcription" << std::endl;
    std::cout << "  GET  /results/<job_id> - Get transcription results" << std::endl;
    std::cout << "  GET  /status - Get service status" << std::endl;
    std::cout << "  GET  /health - Health check" << std::endl;
    std::cout << "\nPress Ctrl+C to shutdown..." << std::endl;

    while (!shutdown_requested) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    std::cout << "Shutting down..." << std::endl;
    server->stop();
    job_queue->stop();

    if (server_thread.joinable()) {
        server_thread.join();
    }
    if (cleanup_thread.joinable()) {
        cleanup_thread.join();
    }

    std::cout << "STT Service stopped" << std::endl;
    return 0;
}