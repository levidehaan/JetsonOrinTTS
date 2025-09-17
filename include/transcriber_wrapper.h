#ifndef TRANSCRIBER_WRAPPER_H
#define TRANSCRIBER_WRAPPER_H

#include "common.h"
#include <memory>

namespace stt {

class TranscriberWrapper {
public:
    TranscriberWrapper(const std::string& model_size = "base");
    ~TranscriberWrapper();

    bool initialize();
    TranscriptionResult transcribe(const std::string& audio_file_path);
    void set_compute_type(const std::string& compute_type);

private:
    std::string model_size_;
    std::string compute_type_;
    void* whisper_model_;
    bool initialized_;
};

}

#endif