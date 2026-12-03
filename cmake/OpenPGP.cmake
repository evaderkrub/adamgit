find_program(CARGO cargo REQUIRED)
find_program(RUSTC rustc REQUIRED)
execute_process(COMMAND "${RUSTC}" -vV OUTPUT_VARIABLE rust_version COMMAND_ERROR_IS_FATAL ANY)
string(REGEX MATCH "host: ([^\r\n]+)" host_line "${rust_version}")
set(pgp_target "${CMAKE_MATCH_1}")
set(pgp_dir "${CMAKE_BINARY_DIR}/pgp")
set(pgp_manifest "${CMAKE_SOURCE_DIR}/cmake/openpgp/Cargo.toml")
set(pgp_lib "${pgp_dir}/${pgp_target}/release/${CMAKE_STATIC_LIBRARY_PREFIX}adamgit_pgp${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(pgp_flags "")
if(MSVC)
  set(pgp_flags "-C target-feature=+crt-static")
endif()
add_custom_command(OUTPUT "${pgp_lib}"
  COMMAND ${CMAKE_COMMAND} -E env "RUSTFLAGS=${pgp_flags}" "${CARGO}" build --locked --release
          --manifest-path "${pgp_manifest}" --target "${pgp_target}" --target-dir "${pgp_dir}"
  DEPENDS "${pgp_manifest}" cmake/openpgp/Cargo.lock cmake/openpgp/src/lib.rs
  VERBATIM)
add_custom_target(openpgp_build DEPENDS "${pgp_lib}")
add_library(openpgp STATIC IMPORTED)
set_target_properties(openpgp PROPERTIES IMPORTED_LOCATION "${pgp_lib}")
add_dependencies(openpgp openpgp_build)
if(WIN32)
  target_link_libraries(openpgp INTERFACE bcrypt ntdll userenv ws2_32 advapi32 shell32 ole32 synchronization)
elseif(APPLE)
  target_link_libraries(openpgp INTERFACE "-framework Security" "-framework SystemConfiguration" "-framework CoreFoundation")
else()
  target_link_libraries(openpgp INTERFACE ${CMAKE_DL_LIBS} pthread m)
endif()

