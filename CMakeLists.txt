cmake_minimum_required(VERSION 3.16)
project(OmarBookCipher VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Keep the built executables self-contained (static C runtime with MSVC).
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(sqlite3 STATIC third_party/sqlite3.c)
target_include_directories(sqlite3 PUBLIC third_party)
if(MSVC)
  target_compile_definitions(sqlite3 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(WIN32)
  enable_language(RC)

  # Generate a small .rc with absolute paths so RC/windres can find the
  # manifest and icon regardless of the build directory.
  file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/app.manifest" OMAR_MANIFEST)
  file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/app.ico" OMAR_ICON)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/app_resource.rc"
       "1 24 \"${OMAR_MANIFEST}\"\n1 ICON \"${OMAR_ICON}\"\n")

  add_executable(OmarBookCipher WIN32
    src/main.cpp
    src/core.cpp
    src/database.cpp
    src/platform.cpp
    src/ui_common.cpp
    src/ui_decode.cpp
    src/ui_editor.cpp
    src/ui_key.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/app_resource.rc"
  )
  target_include_directories(OmarBookCipher PRIVATE src third_party)
  target_compile_definitions(OmarBookCipher PRIVATE UNICODE _UNICODE)
  target_link_libraries(OmarBookCipher PRIVATE
    sqlite3 comctl32 comdlg32 shell32 gdi32 user32 advapi32 ole32 uuid)
  if(MSVC)
    target_compile_options(OmarBookCipher PRIVATE /W3 /utf-8)
  else()
    target_compile_options(OmarBookCipher PRIVATE -O2 -Wall -Wextra)
    target_link_options(OmarBookCipher PRIVATE -mwindows -static)
  endif()

  add_executable(omarbook_tests
    tests/test_main.cpp
    src/core.cpp
    src/database.cpp
  )
  target_include_directories(omarbook_tests PRIVATE src third_party)
  target_link_libraries(omarbook_tests PRIVATE sqlite3)
  if(MSVC)
    target_compile_options(omarbook_tests PRIVATE /W3 /utf-8)
  else()
    target_link_options(omarbook_tests PRIVATE -static)
  endif()
else()
  # On Linux/macOS only the portable core + database tests are built.
  add_executable(omarbook_tests
    tests/test_main.cpp
    src/core.cpp
    src/database.cpp
  )
  target_include_directories(omarbook_tests PRIVATE src third_party)
  find_package(Threads REQUIRED)
  target_link_libraries(omarbook_tests PRIVATE sqlite3 Threads::Threads ${CMAKE_DL_LIBS} m)
endif()
