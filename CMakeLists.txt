# SPDX-License-Identifier: LGPL-3.0-only
cmake_minimum_required(VERSION 3.20)
project(DarkelfBitTorrent VERSION 0.1.9 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
option(DARKELF_CORE_TESTS_ONLY "Build dependency-free tests only" OFF)

# Strict compiler diagnostics for project source and tests.
option(DARKELF_STRICT_WARNINGS "Enable strict compiler warnings" ON)

if(DARKELF_STRICT_WARNINGS)
  if(MSVC)
    add_compile_options(
      "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
    )
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    add_compile_options(
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wall>"
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wextra>"
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wpedantic>"
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wformat=2>"
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wshadow>"
      "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Wnon-virtual-dtor>"
    )
  endif()
endif()

enable_testing()
add_executable(catalog-tests tests/catalog_tests.cpp)
target_include_directories(catalog-tests PRIVATE src)
set_target_properties(catalog-tests PROPERTIES AUTOMOC OFF)
add_test(NAME catalog-tests COMMAND catalog-tests)
add_executable(rss-directory-tests tests/rss_directory_tests.cpp)
target_include_directories(rss-directory-tests PRIVATE src)
set_target_properties(rss-directory-tests PROPERTIES AUTOMOC OFF)
add_test(NAME rss-directory-tests COMMAND rss-directory-tests)
add_executable(pdf-signature-tests tests/pdf_signature_tests.cpp)
target_include_directories(pdf-signature-tests PRIVATE src)
set_target_properties(pdf-signature-tests PROPERTIES AUTOMOC OFF)
add_test(NAME pdf-signature-tests COMMAND pdf-signature-tests)
add_executable(eta-tests tests/eta_tests.cpp)
target_include_directories(eta-tests PRIVATE src)
set_target_properties(eta-tests PROPERTIES AUTOMOC OFF)
add_test(NAME eta-tests COMMAND eta-tests)
if(DARKELF_CORE_TESTS_ONLY)
  return()
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network)
add_executable(ui-dropdown-tests tests/ui_dropdown_tests.cpp)
target_compile_definitions(ui-dropdown-tests PRIVATE QT_NO_KEYWORDS)
target_include_directories(ui-dropdown-tests PRIVATE src)
target_link_libraries(ui-dropdown-tests PRIVATE Qt6::Widgets)
set_target_properties(ui-dropdown-tests PROPERTIES AUTOMOC OFF)
add_test(NAME ui-dropdown-tests COMMAND ui-dropdown-tests)
set_tests_properties(ui-dropdown-tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_executable(media-catalog-tests tests/media_catalog_tests.cpp)
target_include_directories(media-catalog-tests PRIVATE src)
target_link_libraries(media-catalog-tests PRIVATE Qt6::Core)
set_target_properties(media-catalog-tests PROPERTIES AUTOMOC OFF)
add_test(NAME media-catalog-tests COMMAND media-catalog-tests)
add_executable(rss-catalog-tests tests/rss_catalog_tests.cpp)
target_include_directories(rss-catalog-tests PRIVATE src)
target_link_libraries(rss-catalog-tests PRIVATE Qt6::Core)
set_target_properties(rss-catalog-tests PROPERTIES AUTOMOC OFF)
add_test(NAME rss-catalog-tests COMMAND rss-catalog-tests)
add_executable(rss-pdf-tests tests/rss_pdf_tests.cpp)
target_include_directories(rss-pdf-tests PRIVATE src)
target_link_libraries(rss-pdf-tests PRIVATE Qt6::Gui)
set_target_properties(rss-pdf-tests PROPERTIES AUTOMOC OFF)
add_test(NAME rss-pdf-tests COMMAND rss-pdf-tests)
set_tests_properties(rss-pdf-tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_executable(pdf-catalog-tests tests/pdf_catalog_tests.cpp)
target_include_directories(pdf-catalog-tests PRIVATE src)
target_link_libraries(pdf-catalog-tests PRIVATE Qt6::Core)
set_target_properties(pdf-catalog-tests PROPERTIES AUTOMOC OFF)
add_test(NAME pdf-catalog-tests COMMAND pdf-catalog-tests)
find_package(LibtorrentRasterbar 2.0 CONFIG QUIET)
if(TARGET LibtorrentRasterbar::torrent-rasterbar)
  set(TORRENT_TARGET LibtorrentRasterbar::torrent-rasterbar)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(TORRENT REQUIRED IMPORTED_TARGET libtorrent-rasterbar>=2.0)
  set(TORRENT_TARGET PkgConfig::TORRENT)
endif()
add_executable(DarkelfBitTorrent MACOSX_BUNDLE src/main.cpp)
target_compile_definitions(DarkelfBitTorrent PRIVATE QT_NO_KEYWORDS)
# Opt in explicitly for local builds. Release builds need a separate dependency audit.
set(DARKELF_ZIM_PREFIX "$ENV{DARKELF_ZIM_PREFIX}" CACHE PATH "Optional libzim 9 installation")
if(DARKELF_ZIM_PREFIX)
  find_path(ZIM_HEADERS zim/archive.h PATHS "${DARKELF_ZIM_PREFIX}/include" NO_DEFAULT_PATH REQUIRED)
  find_library(ZIM_LIB NAMES zim PATHS "${DARKELF_ZIM_PREFIX}/lib" NO_DEFAULT_PATH REQUIRED)
  target_compile_definitions(DarkelfBitTorrent PRIVATE DARKELF_ZIM_READER)
  target_include_directories(DarkelfBitTorrent SYSTEM PRIVATE "${ZIM_HEADERS}")
  target_link_libraries(DarkelfBitTorrent PRIVATE "${ZIM_LIB}")
  add_executable(zim-reader-tests tests/zim_reader_tests.cpp)
  set_target_properties(zim-reader-tests PROPERTIES AUTOMOC OFF)
  target_compile_definitions(zim-reader-tests PRIVATE QT_NO_KEYWORDS)
  target_include_directories(zim-reader-tests PRIVATE src)
  target_include_directories(zim-reader-tests SYSTEM PRIVATE "${ZIM_HEADERS}")
  target_link_libraries(zim-reader-tests PRIVATE Qt6::Widgets "${ZIM_LIB}")
  add_test(NAME zim-reader-tests COMMAND zim-reader-tests)
  set_tests_properties(zim-reader-tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
endif()
target_link_libraries(DarkelfBitTorrent PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network ${TORRENT_TARGET})
set_target_properties(DarkelfBitTorrent PROPERTIES
  OUTPUT_NAME "Darkelf BitTorrent"
  MACOSX_BUNDLE_GUI_IDENTIFIER org.darkelflabs.bittorrent
  MACOSX_BUNDLE_BUNDLE_NAME "Darkelf BitTorrent"
  MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
  MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
if(APPLE)
  enable_language(OBJCXX)
  set_target_properties(DarkelfBitTorrent PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_sources(DarkelfBitTorrent PRIVATE src/macchrome.mm src/rss_webpage.mm)
  set_source_files_properties(src/rss_webpage.mm tests/rss_webpage_tests.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(DarkelfBitTorrent PRIVATE "-framework WebKit" "-framework PDFKit")
  add_executable(rss-webpage-tests tests/rss_webpage_tests.mm src/rss_webpage.mm)
  target_include_directories(rss-webpage-tests PRIVATE src)
  target_compile_definitions(rss-webpage-tests PRIVATE DARKELF_WEBPAGE_TEST QT_NO_KEYWORDS)
  set_target_properties(rss-webpage-tests PROPERTIES AUTOMOC OFF OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_link_libraries(rss-webpage-tests PRIVATE Qt6::Gui "-framework WebKit" "-framework Cocoa" "-framework PDFKit")
  add_test(NAME rss-webpage-tests COMMAND rss-webpage-tests)
  set_tests_properties(rss-webpage-tests PROPERTIES TIMEOUT 75)
  target_link_libraries(DarkelfBitTorrent PRIVATE "-framework Cocoa")
  add_custom_command(TARGET DarkelfBitTorrent POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:DarkelfBitTorrent>/Contents/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/plugin_host.py"
       "$<TARGET_BUNDLE_DIR:DarkelfBitTorrent>/Contents/Resources/plugin_host.py")
else()
  add_custom_command(TARGET DarkelfBitTorrent POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/plugin_host.py" "$<TARGET_FILE_DIR:DarkelfBitTorrent>/plugin_host.py")
endif()

# BEGIN DARK ELF NATIVE BRANDING
set_target_properties(DarkelfBitTorrent PROPERTIES AUTORCC ON)
target_sources(DarkelfBitTorrent PRIVATE branding/branding.qrc)
if(APPLE)
  set(DARKELF_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/branding/darkelf-bittorrent.icns")
  set_source_files_properties("${DARKELF_APP_ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(DarkelfBitTorrent PRIVATE "${DARKELF_APP_ICON}")
  set_target_properties(DarkelfBitTorrent PROPERTIES
    MACOSX_BUNDLE_ICON_FILE "darkelf-bittorrent.icns")
elseif(WIN32)
  enable_language(RC)
  configure_file(branding/windows-icon.rc.in
    "${CMAKE_CURRENT_BINARY_DIR}/darkelf-icon.rc" @ONLY)
  set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/darkelf-icon.rc" PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/branding/darkelf-bittorrent.ico")
  target_sources(DarkelfBitTorrent PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/darkelf-icon.rc")
endif()
# END DARK ELF NATIVE BRANDING
