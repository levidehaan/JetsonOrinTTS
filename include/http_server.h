#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include "common.h"
#include "db_manager.h"
#include "job_queue.h"
#include "transcriber_wrapper.h"
#include <crow.h>
#include <memory>

namespace stt {

class HttpServer {
public:
    HttpServer(int port, std::shared_ptr<DatabaseManager> db_manager,
               std::shared_ptr<JobQueue> job_queue);
    ~HttpServer();

    void start();
    void stop();

private:
    crow::SimpleApp app_;
    int port_;
    std::shared_ptr<DatabaseManager> db_manager_;
    std::shared_ptr<JobQueue> job_queue_;

    void setup_routes();
    std::string save_uploaded_file(const std::string& content, const std::string& filename);
    bool validate_audio_file(const std::string& file_path);
};

}

#endif