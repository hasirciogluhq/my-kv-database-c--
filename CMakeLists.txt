cmake_minimum_required(VERSION 3.20)
project(MyKvDb LANGUAGES CXX)

if(POLICY CMP0167)
    cmake_policy(SET CMP0167 NEW)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Boost REQUIRED COMPONENTS filesystem thread)

include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${Boost_INCLUDE_DIRS}
)

set(MYKVDB_COMMON_SOURCES
    src/kv/database.cpp
    src/network/buffer.cpp
    src/network/packets.cpp
    src/network/tcp_server.cpp
)

add_library(MyKvDbCore
    ${MYKVDB_COMMON_SOURCES}
)

target_link_libraries(MyKvDbCore PUBLIC Boost::boost Boost::filesystem Boost::thread)
target_include_directories(MyKvDbCore PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(MyKvDb
    main.cpp
)

target_link_libraries(MyKvDb PRIVATE MyKvDbCore)

add_library(MyKvDbCppClient
    src/clients/cpp/kv_client.cpp
    src/network/buffer.cpp
)

target_link_libraries(MyKvDbCppClient PUBLIC Boost::boost)
target_include_directories(MyKvDbCppClient PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(TestClient
    test_client.cpp
)

target_link_libraries(TestClient PRIVATE MyKvDbCppClient)

add_executable(KvCppClientExample
    clients/cpp/example.cpp
)

target_link_libraries(KvCppClientExample PRIVATE MyKvDbCppClient)

add_executable(LocalApiExample
    examples/cpp/local_api_example.cpp
)

target_link_libraries(LocalApiExample PRIVATE MyKvDbCore)
