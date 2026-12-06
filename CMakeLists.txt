cmake_minimum_required(VERSION 3.22)
project(mp3edit VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(MP3EDIT_STATIC_TAGLIB "Link against a static TagLib (used for AppImage builds)" OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib>=2.0)

add_executable(mp3edit
  src/main.cpp
  src/mainwindow.cpp
  src/mainwindow.h
  src/tagdocument.cpp
  src/tagdocument.h
  src/artpanel.cpp
  src/artpanel.h
  src/framestable.cpp
  src/framestable.h
  src/tagutil.cpp
  src/tagutil.h
)

target_compile_definitions(mp3edit PRIVATE
  MP3EDIT_VERSION="${PROJECT_VERSION}"
  QT_NO_KEYWORDS
)
target_compile_options(mp3edit PRIVATE -Wall -Wextra)
target_link_libraries(mp3edit PRIVATE Qt6::Widgets PkgConfig::TAGLIB)

if(MP3EDIT_STATIC_TAGLIB)
  find_package(ZLIB REQUIRED)
  target_link_libraries(mp3edit PRIVATE ZLIB::ZLIB)
endif()

include(GNUInstallDirs)
install(TARGETS mp3edit RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/mp3edit.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/mp3edit.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

option(MP3EDIT_BUILD_TESTS "Build the TagDocument test program" OFF)
if(MP3EDIT_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Gui)
  add_executable(tagdocument_test
    tests/tagdocument_test.cpp
    src/tagdocument.cpp
    src/tagutil.cpp
  )
  target_compile_definitions(tagdocument_test PRIVATE QT_NO_KEYWORDS)
  target_link_libraries(tagdocument_test PRIVATE Qt6::Gui PkgConfig::TAGLIB)
  if(MP3EDIT_STATIC_TAGLIB)
    target_link_libraries(tagdocument_test PRIVATE ZLIB::ZLIB)
  endif()
endif()
