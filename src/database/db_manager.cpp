#include "db_manager.h"
#include <iostream>
#include <sstream>
#include <random>
#include <iomanip>
#include <chrono>

namespace stt {

DatabaseManager::DatabaseManager(const std::string& db_path)
    : db_path_(db_path), db_(nullptr) {}

DatabaseManager::~DatabaseManager() {
    if (db_) {
        sqlite3_close(db_);
    }
}

bool DatabaseManager::initialize() {
    int rc = sqlite3_open(db_path_.c_str(), &db_);
    if (rc != SQLITE_OK) {
        std::cerr << "Cannot open database: " << sqlite3_errmsg(db_) << std::endl;
        return false;
    }

    std::string create_table_sql = R"(
        CREATE TABLE IF NOT EXISTS transcription_jobs (
            job_id TEXT PRIMARY KEY,
            file_path TEXT NOT NULL,
            status TEXT NOT NULL,
            created_at INTEGER NOT NULL,
            started_at INTEGER,
            completed_at INTEGER,
            processing_time_seconds REAL,
            result_text TEXT,
            error_message TEXT,
            model_used TEXT,
            confidence_score REAL,
            language TEXT,
            duration_seconds REAL
        );
        CREATE INDEX IF NOT EXISTS idx_status ON transcription_jobs(status);
        CREATE INDEX IF NOT EXISTS idx_created_at ON transcription_jobs(created_at);
    )";

    return execute_query(create_table_sql);
}

bool DatabaseManager::execute_query(const std::string& query) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    char* err_msg = nullptr;
    int rc = sqlite3_exec(db_, query.c_str(), nullptr, nullptr, &err_msg);

    if (rc != SQLITE_OK) {
        std::cerr << "SQL error: " << err_msg << std::endl;
        sqlite3_free(err_msg);
        return false;
    }
    return true;
}

std::string DatabaseManager::generate_job_id() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);

    std::stringstream ss;
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);

    ss << "job_" << time_t << "_";
    for (int i = 0; i < 8; ++i) {
        ss << std::hex << dis(gen);
    }

    return ss.str();
}

std::string DatabaseManager::create_job(const std::string& file_path) {
    std::string job_id = generate_job_id();
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    std::lock_guard<std::mutex> lock(db_mutex_);

    sqlite3_stmt* stmt;
    std::string sql = "INSERT INTO transcription_jobs (job_id, file_path, status, created_at) VALUES (?, ?, ?, ?)";

    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Failed to prepare statement: " << sqlite3_errmsg(db_) << std::endl;
        return "";
    }

    sqlite3_bind_text(stmt, 1, job_id.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, file_path.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, "PENDING", -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 4, timestamp);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        std::cerr << "Failed to execute statement: " << sqlite3_errmsg(db_) << std::endl;
        sqlite3_finalize(stmt);
        return "";
    }

    sqlite3_finalize(stmt);
    return job_id;
}

bool DatabaseManager::update_job_status(const std::string& job_id, JobStatus status) {
    std::lock_guard<std::mutex> lock(db_mutex_);

    std::string status_str;
    switch (status) {
        case JobStatus::PENDING: status_str = "PENDING"; break;
        case JobStatus::PROCESSING: status_str = "PROCESSING"; break;
        case JobStatus::COMPLETED: status_str = "COMPLETED"; break;
        case JobStatus::FAILED: status_str = "FAILED"; break;
    }

    sqlite3_stmt* stmt;
    std::string sql;

    if (status == JobStatus::PROCESSING) {
        sql = "UPDATE transcription_jobs SET status = ?, started_at = ? WHERE job_id = ?";
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            return false;
        }
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
        sqlite3_bind_text(stmt, 1, status_str.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_int64(stmt, 2, timestamp);
        sqlite3_bind_text(stmt, 3, job_id.c_str(), -1, SQLITE_STATIC);
    } else {
        sql = "UPDATE transcription_jobs SET status = ? WHERE job_id = ?";
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            return false;
        }
        sqlite3_bind_text(stmt, 1, status_str.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, job_id.c_str(), -1, SQLITE_STATIC);
    }

    bool success = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return success;
}

bool DatabaseManager::update_job_result(const std::string& job_id, const TranscriptionResult& result, double processing_time) {
    std::lock_guard<std::mutex> lock(db_mutex_);

    sqlite3_stmt* stmt;
    std::string sql = R"(
        UPDATE transcription_jobs
        SET status = 'COMPLETED',
            completed_at = ?,
            processing_time_seconds = ?,
            result_text = ?,
            confidence_score = ?,
            language = ?,
            duration_seconds = ?,
            model_used = 'faster-whisper-base'
        WHERE job_id = ?
    )";

    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    sqlite3_bind_int64(stmt, 1, timestamp);
    sqlite3_bind_double(stmt, 2, processing_time);
    sqlite3_bind_text(stmt, 3, result.text.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 4, result.avg_confidence);
    sqlite3_bind_text(stmt, 5, result.language.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 6, result.duration_seconds);
    sqlite3_bind_text(stmt, 7, job_id.c_str(), -1, SQLITE_STATIC);

    bool success = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return success;
}

bool DatabaseManager::update_job_error(const std::string& job_id, const std::string& error_message) {
    std::lock_guard<std::mutex> lock(db_mutex_);

    sqlite3_stmt* stmt;
    std::string sql = "UPDATE transcription_jobs SET status = 'FAILED', error_message = ?, completed_at = ? WHERE job_id = ?";

    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    sqlite3_bind_text(stmt, 1, error_message.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 2, timestamp);
    sqlite3_bind_text(stmt, 3, job_id.c_str(), -1, SQLITE_STATIC);

    bool success = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return success;
}

std::optional<TranscriptionJob> DatabaseManager::get_job(const std::string& job_id) {
    std::lock_guard<std::mutex> lock(db_mutex_);

    sqlite3_stmt* stmt;
    std::string sql = "SELECT * FROM transcription_jobs WHERE job_id = ?";

    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return std::nullopt;
    }

    sqlite3_bind_text(stmt, 1, job_id.c_str(), -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        TranscriptionJob job;
        job.job_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        job.file_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));

        std::string status_str = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        if (status_str == "PENDING") job.status = JobStatus::PENDING;
        else if (status_str == "PROCESSING") job.status = JobStatus::PROCESSING;
        else if (status_str == "COMPLETED") job.status = JobStatus::COMPLETED;
        else job.status = JobStatus::FAILED;

        job.created_at = std::chrono::system_clock::from_time_t(sqlite3_column_int64(stmt, 3));

        if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) {
            job.started_at = std::chrono::system_clock::from_time_t(sqlite3_column_int64(stmt, 4));
        }

        if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) {
            job.completed_at = std::chrono::system_clock::from_time_t(sqlite3_column_int64(stmt, 5));
        }

        job.processing_time_seconds = sqlite3_column_double(stmt, 6);

        if (sqlite3_column_type(stmt, 7) != SQLITE_NULL) {
            job.result_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        }

        if (sqlite3_column_type(stmt, 8) != SQLITE_NULL) {
            job.error_message = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
        }

        if (sqlite3_column_type(stmt, 9) != SQLITE_NULL) {
            job.model_used = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
        }

        job.confidence_score = sqlite3_column_double(stmt, 10);

        sqlite3_finalize(stmt);
        return job;
    }

    sqlite3_finalize(stmt);
    return std::nullopt;
}

std::vector<TranscriptionJob> DatabaseManager::get_pending_jobs() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    std::vector<TranscriptionJob> jobs;

    sqlite3_stmt* stmt;
    std::string sql = "SELECT job_id, file_path, created_at FROM transcription_jobs WHERE status = 'PENDING' ORDER BY created_at ASC";

    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        return jobs;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        TranscriptionJob job;
        job.job_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        job.file_path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        job.status = JobStatus::PENDING;
        job.created_at = std::chrono::system_clock::from_time_t(sqlite3_column_int64(stmt, 2));
        jobs.push_back(job);
    }

    sqlite3_finalize(stmt);
    return jobs;
}

bool DatabaseManager::cleanup_old_jobs(int days_to_keep) {
    auto now = std::chrono::system_clock::now();
    auto cutoff = now - std::chrono::hours(24 * days_to_keep);
    auto cutoff_timestamp = std::chrono::duration_cast<std::chrono::seconds>(cutoff.time_since_epoch()).count();

    std::stringstream ss;
    ss << "DELETE FROM transcription_jobs WHERE created_at < " << cutoff_timestamp;

    return execute_query(ss.str());
}

}