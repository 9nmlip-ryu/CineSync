qt_add_executable(CineSyncNative MACOSX_BUNDLE entry.cpp dialogs.cpp mac/checks.cpp)
target_link_libraries(CineSyncNative PRIVATE cinesyncObjects)
set_target_properties(CineSyncNative PROPERTIES OUTPUT_NAME CineSync
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/mac/Info.plist.in")
if(CINESYNC_BETA)
  target_compile_definitions(CineSyncNative PRIVATE CINESYNC_BETA=1)
endif()
add_dependencies(CineSyncNative CineSyncTransfer CineSyncIcons)
add_custom_command(TARGET CineSyncNative POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:CineSyncNative>/worker"
  COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:CineSyncTransfer>" "$<TARGET_FILE_DIR:CineSyncNative>/worker/CineSyncTransfer")
enable_testing()
add_executable(CineSyncRoomTests sync_tests.cpp)
target_link_libraries(CineSyncRoomTests PRIVATE synchronization)
add_test(NAME room-loopback COMMAND CineSyncRoomTests)
add_executable(CineSyncMumbleTests mumble_tests.cpp)
target_link_libraries(CineSyncMumbleTests PRIVATE synchronization)
add_test(NAME mumble-sync COMMAND CineSyncMumbleTests)
set_tests_properties(room-loopback mumble-sync PROPERTIES TIMEOUT 120)
