cmake_minimum_required(VERSION 3.20)

# La versión sale del tag de git (v1.2.3) en CI; sin tag se compila como 0.0.0.
set(CRONK_VERSION "0.0.0" CACHE STRING "Versión de Cronk")
project(cronk VERSION ${CRONK_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(CRONK_BUILD_GUI "Compilar la interfaz GTK 4" ON)
option(CRONK_BUILD_TESTS "Compilar las pruebas" ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GMP REQUIRED IMPORTED_TARGET gmp gmpxx)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ------------------------------------------------------------------ núcleo (sin interfaz)
add_library(cronk_core STATIC
  src/core/bytes.cpp
  src/core/random.cpp
  src/core/matrix_group.cpp
  src/core/profiles.cpp
  src/core/sbox.cpp
  src/core/round_engine.cpp
  src/core/modes.cpp
  src/core/keys.cpp
  src/core/base64.cpp
  src/core/cryptor.cpp
)
target_include_directories(cronk_core PUBLIC src)
target_link_libraries(cronk_core PUBLIC PkgConfig::GMP)
target_compile_definitions(cronk_core PUBLIC CRONK_VERSION="${PROJECT_VERSION}")
if(WIN32)
  target_link_libraries(cronk_core PUBLIC bcrypt)
endif()

# ------------------------------------------------------------------ línea de comandos
add_executable(cronk-cli src/cli/main.cpp)
target_link_libraries(cronk-cli PRIVATE cronk_core)

# ------------------------------------------------------------------ interfaz GTK 4
if(CRONK_BUILD_GUI)
  pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4>=4.14)
  add_executable(cronk WIN32
    src/ui/main.cpp
    src/ui/app.cpp
    src/ui/state.cpp
    src/ui/widgets.cpp
    src/ui/theme.cpp
    src/ui/page_text.cpp
    src/ui/page_files.cpp
    src/ui/page_keys.cpp
    src/ui/page_process.cpp
    src/ui/page_history.cpp
    src/ui/page_settings.cpp
  )
  target_link_libraries(cronk PRIVATE cronk_core PkgConfig::GTK4)
  if(WIN32)
    enable_language(RC)
    set(CRONK_ICO "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/cronk.ico")
    configure_file(packaging/windows/cronk.rc.in ${CMAKE_CURRENT_BINARY_DIR}/cronk.rc @ONLY)
    target_sources(cronk PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/cronk.rc)
  endif()
  install(TARGETS cronk RUNTIME DESTINATION bin)
  install(FILES packaging/linux/cronk.desktop DESTINATION share/applications)
  install(FILES packaging/linux/cronk.svg DESTINATION share/icons/hicolor/scalable/apps)
endif()

install(TARGETS cronk-cli RUNTIME DESTINATION bin)

# ------------------------------------------------------------------ pruebas
if(CRONK_BUILD_TESTS)
  enable_testing()
  add_executable(cronk-tests tests/test_core.cpp)
  target_link_libraries(cronk-tests PRIVATE cronk_core)
  add_test(NAME nucleo COMMAND cronk-tests)
endif()
