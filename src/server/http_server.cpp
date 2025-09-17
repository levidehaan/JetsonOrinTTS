#include "http_server.h"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <chrono>
#include <array>
#include <memory>
#include <cstdio>

namespace stt {

HttpServer::HttpServer(int port, std::shared_ptr<DatabaseManager> db_manager,
                       std::shared_ptr<JobQueue> job_queue)
    : port_(port), db_manager_(db_manager), job_queue_(job_queue) {
    setup_routes();
}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::setup_routes() {
    CROW_ROUTE(app_, "/upload").methods(crow::HTTPMethod::Post)
    ([this](const crow::request& req) {
        nlohmann::json response;

        auto content_type = req.get_header_value("Content-Type");
        if (content_type.find("multipart/form-data") == std::string::npos) {
            response["error"] = "Invalid content type. Expected multipart/form-data";
            return crow::response(400, response.dump());
        }

        crow::multipart::message msg(req);
        auto part = msg.get_part_by_name("audio");

        if (!part.body.empty()) {
            std::string filename = "audio_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());

            auto header_it = part.headers.find("Content-Disposition");
            if (header_it != part.headers.end()) {
                auto& header = header_it->second;
                auto filename_pos = header.value.find("filename=\"");
                if (filename_pos != std::string::npos) {
                    filename_pos += 10;
                    auto filename_end = header.value.find("\"", filename_pos);
                    if (filename_end != std::string::npos) {
                        filename = header.value.substr(filename_pos, filename_end - filename_pos);
                    }
                }
            }

            std::string file_path = save_uploaded_file(part.body, filename);

            if (file_path.empty()) {
                response["error"] = "Failed to save uploaded file";
                return crow::response(500, response.dump());
            }

            if (!validate_audio_file(file_path)) {
                std::filesystem::remove(file_path);
                response["error"] = "Invalid audio file format";
                return crow::response(400, response.dump());
            }

            std::string job_id = db_manager_->create_job(file_path);
            if (job_id.empty()) {
                std::filesystem::remove(file_path);
                response["error"] = "Failed to create job";
                return crow::response(500, response.dump());
            }

            auto job = db_manager_->get_job(job_id);
            if (job.has_value()) {
                job_queue_->add_job(job.value());
            }

            response["job_id"] = job_id;
            response["status"] = "queued";
            response["message"] = "Audio file uploaded successfully and queued for processing";

            return crow::response(200, response.dump());
        }

        response["error"] = "No audio file provided";
        return crow::response(400, response.dump());
    });

    CROW_ROUTE(app_, "/results/<string>").methods(crow::HTTPMethod::Get)
    ([this](const std::string& job_id) {
        nlohmann::json response;

        auto job = db_manager_->get_job(job_id);
        if (!job.has_value()) {
            response["error"] = "Job not found";
            return crow::response(404, response.dump());
        }

        response["job_id"] = job->job_id;

        switch (job->status) {
            case JobStatus::PENDING:
                response["status"] = "pending";
                response["position_in_queue"] = job_queue_->get_queue_size();
                break;
            case JobStatus::PROCESSING:
                response["status"] = "processing";
                break;
            case JobStatus::COMPLETED:
                response["status"] = "completed";
                response["transcription"] = job->result_text;
                response["processing_time_seconds"] = job->processing_time_seconds;
                response["confidence_score"] = job->confidence_score;
                response["model_used"] = job->model_used;
                break;
            case JobStatus::FAILED:
                response["status"] = "failed";
                response["error"] = job->error_message;
                break;
        }

        auto created_time = std::chrono::duration_cast<std::chrono::seconds>(
            job->created_at.time_since_epoch()).count();
        response["created_at"] = created_time;

        if (job->status == JobStatus::COMPLETED || job->status == JobStatus::FAILED) {
            auto completed_time = std::chrono::duration_cast<std::chrono::seconds>(
                job->completed_at.time_since_epoch()).count();
            response["completed_at"] = completed_time;
        }

        return crow::response(200, response.dump());
    });

    CROW_ROUTE(app_, "/status").methods(crow::HTTPMethod::Get)
    ([this]() {
        nlohmann::json response;
        response["status"] = "running";
        response["queue_size"] = job_queue_->get_queue_size();
        response["queue_running"] = job_queue_->is_running();
        return crow::response(200, response.dump());
    });

    CROW_ROUTE(app_, "/youtube").methods(crow::HTTPMethod::Post)
    ([this](const crow::request& req) {
        nlohmann::json response;

        try {
            auto json_body = nlohmann::json::parse(req.body);

            if (!json_body.contains("url")) {
                response["error"] = "Missing 'url' field in request body";
                return crow::response(400, response.dump());
            }

            std::string youtube_url = json_body["url"];

            // Download audio using Python script
            std::string command = "bash -c 'source .venv_cuda/bin/activate && python3 youtube_downloader.py \"" + youtube_url + "\" uploads 2>/dev/null'";

            std::array<char, 128> buffer;
            std::string result;
            std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(command.c_str(), "r"), pclose);

            if (!pipe) {
                response["error"] = "Failed to execute download command";
                return crow::response(500, response.dump());
            }

            while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
                result += buffer.data();
            }

            if (result.empty()) {
                response["error"] = "Empty response from downloader";
                return crow::response(500, response.dump());
            }

            nlohmann::json download_result = nlohmann::json::parse(result);

            if (!download_result["success"].get<bool>()) {
                response["error"] = "Download failed: " + download_result["error"].get<std::string>();
                return crow::response(400, response.dump());
            }

            std::string audio_file_path = download_result["audio_file"];

            // Create transcription job
            std::string job_id = db_manager_->create_job(audio_file_path);
            if (job_id.empty()) {
                response["error"] = "Failed to create transcription job";
                return crow::response(500, response.dump());
            }

            auto job = db_manager_->get_job(job_id);
            if (job.has_value()) {
                job_queue_->add_job(job.value());
            }

            response["job_id"] = job_id;
            response["status"] = "queued";
            response["message"] = "YouTube audio downloaded and queued for transcription";
            response["video_info"] = {
                {"title", download_result.value("title", "Unknown")},
                {"duration", download_result.value("duration", 0)},
                {"uploader", download_result.value("uploader", "Unknown")},
                {"file_size", download_result.value("file_size", 0)}
            };

            return crow::response(200, response.dump());

        } catch (const std::exception& e) {
            response["error"] = "Request processing error: " + std::string(e.what());
            return crow::response(400, response.dump());
        }
    });

    CROW_ROUTE(app_, "/health").methods(crow::HTTPMethod::Get)
    ([]() {
        return crow::response(200, "OK");
    });
}

std::string HttpServer::save_uploaded_file(const std::string& content, const std::string& filename) {
    std::string upload_dir = "uploads";
    std::filesystem::create_directories(upload_dir);

    std::string file_path = upload_dir + "/" + filename;

    std::ofstream file(file_path, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Failed to open file for writing: " << file_path << std::endl;
        return "";
    }

    file.write(content.data(), content.size());
    file.close();

    return std::filesystem::absolute(file_path).string();
}

bool HttpServer::validate_audio_file(const std::string& file_path) {
    if (!std::filesystem::exists(file_path)) {
        return false;
    }

    auto file_size = std::filesystem::file_size(file_path);
    if (file_size < 100) {
        return false;
    }

    std::string extension = std::filesystem::path(file_path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);

    std::vector<std::string> valid_extensions = {
        ".wav", ".mp3", ".m4a", ".flac", ".ogg", ".opus", ".mp4", ".mkv", ".webm"
    };

    return std::find(valid_extensions.begin(), valid_extensions.end(), extension) != valid_extensions.end();
}

void HttpServer::start() {
    std::cout << "Starting HTTP server on port " << port_ << std::endl;
    app_.port(port_).multithreaded().run();
}

void HttpServer::stop() {
    app_.stop();
    std::cout << "HTTP server stopped" << std::endl;
}

}