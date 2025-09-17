#include "transcriber_wrapper.h"
#include <iostream>
#include <sstream>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <array>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace stt {

TranscriberWrapper::TranscriberWrapper(const std::string& model_size)
    : model_size_(model_size), compute_type_("float16"), whisper_model_(nullptr), initialized_(false) {}

TranscriberWrapper::~TranscriberWrapper() {}

bool TranscriberWrapper::initialize() {
    if (initialized_) return true;

    if (!std::filesystem::exists("transcriber_gpu.py")) {
        std::cerr << "transcriber_gpu.py not found" << std::endl;
        return false;
    }

    initialized_ = true;
    std::cout << "Transcriber initialized with model: " << model_size_ << std::endl;
    return true;
}

std::string exec_command(const char* cmd) {
    std::array<char, 128> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);

    if (!pipe) {
        throw std::runtime_error("popen() failed!");
    }

    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }

    return result;
}

TranscriptionResult TranscriberWrapper::transcribe(const std::string& audio_file_path) {
    TranscriptionResult result;

    if (!initialized_) {
        std::cerr << "Transcriber not initialized" << std::endl;
        return result;
    }

    try {
        std::string command = "bash -c 'source .venv_cuda/bin/activate && python3 transcriber_gpu.py \"" + audio_file_path + "\" " + model_size_ + " 2>/dev/null'";
        std::string json_output = exec_command(command.c_str());

        if (json_output.empty()) {
            std::cerr << "Empty output from transcriber" << std::endl;
            return result;
        }

        nlohmann::json json_result = nlohmann::json::parse(json_output);

        if (!json_result["success"].get<bool>()) {
            std::cerr << "Transcription failed: " << json_result["error"].get<std::string>() << std::endl;
            return result;
        }

        result.text = json_result["text"].get<std::string>();
        result.language = json_result["language"].get<std::string>();
        result.duration_seconds = json_result["duration"].get<double>();
        result.avg_confidence = json_result["avg_confidence"].get<float>();

        if (json_result.contains("segments")) {
            for (const auto& seg : json_result["segments"]) {
                TranscriptionSegment ts;
                ts.start = seg["start"].get<double>();
                ts.end = seg["end"].get<double>();
                ts.text = seg["text"].get<std::string>();
                ts.confidence = seg["confidence"].get<float>();
                result.segments.push_back(ts);
            }
        }

    } catch (const std::exception& e) {
        std::cerr << "Error during transcription: " << e.what() << std::endl;
        return result;
    }

    return result;
}

void TranscriberWrapper::set_compute_type(const std::string& compute_type) {
    compute_type_ = compute_type;
}

}