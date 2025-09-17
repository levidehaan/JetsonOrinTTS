cmake_minimum_required(VERSION 3.14)
project(STTService VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release)
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native")

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

include(FetchContent)

FetchContent_Declare(
    crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG v1.0+5
)
FetchContent_MakeAvailable(crow)

FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.2
)
FetchContent_MakeAvailable(json)

include_directories(${CMAKE_SOURCE_DIR}/include)

set(SOURCES
    src/server/main.cpp
    src/server/http_server.cpp
    src/queue/job_queue.cpp
    src/database/db_manager.cpp
    src/transcriber/transcriber_wrapper.cpp
)

add_executable(stt_service ${SOURCES})

target_link_libraries(stt_service
    PRIVATE
    Threads::Threads
    SQLite::SQLite3
    Crow::Crow
    nlohmann_json::nlohmann_json
    ${CMAKE_DL_LIBS}
)

install(TARGETS stt_service DESTINATION bin)