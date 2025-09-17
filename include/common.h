#ifndef COMMON_H
#define COMMON_H

#include <string>
#include <chrono>
#include <memory>
#include <vector>

namespace stt {

enum class JobStatus {
    PENDING,
    PROCESSING,
    COMPLETED,
    FAILED
};

struct TranscriptionJob {
    std::string job_id;
    std::string file_path;
    JobStatus status;
    std::chrono::system_clock::time_point created_at;
    std::chrono::system_clock::time_point started_at;
    std::chrono::system_clock::time_point completed_at;
    double processing_time_seconds;
    std::string result_text;
    std::string error_message;
    std::string model_used;
    float confidence_score;
};

struct TranscriptionSegment {
    double start;
    double end;
    std::string text;
    float confidence;
};

struct TranscriptionResult {
    std::string text;
    std::vector<TranscriptionSegment> segments;
    std::string language;
    double duration_seconds;
    float avg_confidence;
};

}

#endif