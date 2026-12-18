# Loaded only for the independently built, pinned UCRT64 dependency.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  function(library_runtime_options)
    # The bundled libdatachannel needs <algorithm> with GCC 16.
    target_compile_options(datachannel-static PRIVATE -include algorithm)
    # Boost 1.93 uses Charconv for floating point tracker fields.
    find_file(library_charconv libboost_charconv-mt.a PATHS "${CMAKE_PREFIX_PATH}/lib" NO_DEFAULT_PATH REQUIRED)
    target_link_libraries(torrent-rasterbar PRIVATE "${library_charconv}" "-l:libquadmath.a")
    target_precompile_headers(torrent-rasterbar PRIVATE
      <libtorrent/config.hpp> <libtorrent/io_context.hpp> <libtorrent/settings_pack.hpp>
      <libtorrent/torrent_handle.hpp> <libtorrent/alert_types.hpp>)
  endfunction()
  cmake_language(DEFER CALL library_runtime_options)
endif()
