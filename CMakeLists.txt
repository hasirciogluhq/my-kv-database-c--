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
    ${CMAKE_SOURCE_DIR}/include
    ${Protobuf_INCLUDE_DIRS}
    ${Boost_INCLUDE_DIRS}
)
link_directories(/usr/local/lib)

# Server executable
add_executable(MyKvDb
    main.cpp
    src/file_manager.cpp
    src/network/buffer.cpp
    src/network/packets.cpp
    src/network/tcp_server.cpp
)

target_link_libraries(MyKvDb PRIVATE Boost::boost Boost::filesystem Boost::thread ${Boost_LIBRARIES})

# Test client executable
add_executable(TestClient
    test_client.cpp
    src/network/buffer.cpp
)

target_link_libraries(TestClient PRIVATE Boost::boost ${Boost_LIBRARIES})