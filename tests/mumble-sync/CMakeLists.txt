# Portable build of the room synchronization code (no PotPlayer/WASAPI), used to
# test Mumble plugin-data sync on macOS/Linux:
#   cmake -S tests/mumble-sync -B build-mumble -G Ninja -DCMAKE_PREFIX_PATH=<Qt 6.8>
#   cmake --build build-mumble && ctest --test-dir build-mumble
cmake_minimum_required(VERSION 3.24)
project(CineSyncMumbleSync LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network WebSockets Concurrent)
set(desktop ${CMAKE_CURRENT_SOURCE_DIR}/../../desktop)
add_library(portableSync STATIC
  ${desktop}/chat_image.cpp ${desktop}/cloud.cpp ${desktop}/room_tools.cpp ${desktop}/alignment.cpp
  ${desktop}/routes.cpp ${desktop}/room.cpp ${desktop}/room_host.cpp ${desktop}/room.h ${desktop}/timeline.cpp
  ${desktop}/mumble_sync.cpp ${desktop}/mumble_sync.h ${desktop}/mumble_room.cpp ${desktop}/mumble_wire.h
  ${desktop}/../core/media.cpp platform_stub.cpp)
target_include_directories(portableSync PUBLIC ${desktop})
set_source_files_properties(${desktop}/../core/media.cpp PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:GNU>,-D__declspec(x)=,-fdeclspec>")
target_link_libraries(portableSync PUBLIC Qt6::WebSockets Qt6::Network Qt6::Gui Qt6::Concurrent)
enable_testing()
add_executable(CineSyncMumbleTests ${desktop}/mumble_tests.cpp)
target_link_libraries(CineSyncMumbleTests PRIVATE portableSync)
add_test(NAME mumble-sync COMMAND CineSyncMumbleTests)
set_tests_properties(mumble-sync PROPERTIES TIMEOUT 90)
# The direct-room tests also build here, but their audio-alignment step needs the
# bundled Windows ffmpeg, so they are not registered as a portable test.
add_executable(CineSyncRoomTests ${desktop}/sync_tests.cpp)
target_link_libraries(CineSyncRoomTests PRIVATE portableSync)
add_executable(CineSyncMumbleProbe mumble_probe.cpp)
target_link_libraries(CineSyncMumbleProbe PRIVATE portableSync)
