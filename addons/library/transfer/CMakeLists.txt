cmake_minimum_required(VERSION 3.24)
project(CineSyncTransfer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(CineSyncTransfer main.cpp)
target_compile_definitions(CineSyncTransfer PRIVATE
  NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00
  BOOST_ASIO_NO_DEPRECATED BOOST_SYSTEM_USE_UTF8 BOOST_ASIO_ENABLE_CANCELIO
  TORRENT_LINKING_SHARED TORRENT_ABI_VERSION=2 TORRENT_USE_OPENSSL TORRENT_USE_LIBCRYPTO TORRENT_SSL_PEERS
  OPENSSL_NO_SSL2 OPENSSL_NO_SSL3 OPENSSL_NO_TLS1 OPENSSL_NO_TLS1_1 OPENSSL_NO_DTLS1)
if(NOT EXISTS "${TORRENT_RUNTIME_DIR}/libtorrent-rasterbar.dll.a")
  message(FATAL_ERROR "Build the pinned runtime first with tools/build-transfer.ps1")
endif()
target_link_libraries(CineSyncTransfer PRIVATE "${TORRENT_RUNTIME_DIR}/libtorrent-rasterbar.dll.a" bcrypt mswsock ws2_32 iphlpapi crypt32 ssl crypto)
