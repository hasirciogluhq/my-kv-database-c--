cmake_minimum_required(VERSION 3.20)
project(MyKvDb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_PREFIX_PATH /usr/local)

find_package(gRPC REQUIRED)
find_package(Protobuf REQUIRED)
find_package(Boost REQUIRED COMPONENTS thread filesystem) # opsiyonel

include_directories(
    /usr/local/include
    ./src/**/*.hpp
    ${Protobuf_INCLUDE_DIRS}
    ${Boost_INCLUDE_DIRS}
)
link_directories(/usr/local/lib)

# main.cpp + election.cpp
add_executable(MyKvDb
    src/main.cpp
    src/file_manager.cpp
)

target_link_libraries(MyKvDb PRIVATE Boost::boost Boost::filesystem Boost::thread ${Boost_LIBRARIES})