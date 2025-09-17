#ifndef DB_MANAGER_H
#define DB_MANAGER_H

#include "common.h"
#include <sqlite3.h>
#include <mutex>
#include <optional>

namespace stt {

class DatabaseManager {
public:
    DatabaseManager(const std::string& db_path);
    ~DatabaseManager();

    bool initialize();
    std::string create_job(const std::string& file_path);
    bool update_job_status(const std::string& job_id, JobStatus status);
    bool update_job_result(const std::string& job_id, const TranscriptionResult& result, double processing_time);
    bool update_job_error(const std::string& job_id, const std::string& error_message);
    std::optional<TranscriptionJob> get_job(const std::string& job_id);
    std::vector<TranscriptionJob> get_pending_jobs();
    bool cleanup_old_jobs(int days_to_keep = 7);

private:
    std::string db_path_;
    sqlite3* db_;
    std::mutex db_mutex_;

    bool execute_query(const std::string& query);
    std::string generate_job_id();
};

}

#endif