cmake_minimum_required(VERSION 3.22)
project(mp3edit VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets Multimedia)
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
  src/mp3audio.cpp
  src/mp3audio.h
  src/cutlist.cpp
  src/cutlist.h
  src/cutsaver.cpp
  src/cutsaver.h
  src/audioloader.cpp
  src/audioloader.h
  src/pcmsource.cpp
  src/pcmsource.h
  src/audioplayer.cpp
  src/audioplayer.h
  src/waveformview.cpp
  src/waveformview.h
  src/audiopanel.cpp
  src/audiopanel.h
  src/minimp3.cpp
  resources/resources.qrc
)

target_compile_definitions(mp3edit PRIVATE
  MP3EDIT_VERSION="${PROJECT_VERSION}"
  QT_NO_KEYWORDS
)
target_compile_options(mp3edit PRIVATE -Wall -Wextra)
target_link_libraries(mp3edit PRIVATE Qt6::Widgets Qt6::Multimedia PkgConfig::TAGLIB)

include(GNUInstallDirs)
install(TARGETS mp3edit RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/mp3edit.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/mp3edit.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

option(MP3EDIT_BUILD_TESTS "Build the test programs" OFF)
if(MP3EDIT_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Gui Test)
  add_executable(tagdocument_test
    tests/tagdocument_test.cpp
    src/tagdocument.cpp
    src/tagutil.cpp
  )
  target_compile_definitions(tagdocument_test PRIVATE QT_NO_KEYWORDS)
  target_link_libraries(tagdocument_test PRIVATE Qt6::Gui PkgConfig::TAGLIB)

  add_executable(mp3audio_test
    tests/mp3audio_test.cpp
    src/mp3audio.cpp
  )
  target_compile_definitions(mp3audio_test PRIVATE QT_NO_KEYWORDS)
  target_compile_options(mp3audio_test PRIVATE -Wall -Wextra)
  target_link_libraries(mp3audio_test PRIVATE Qt6::Core)

  add_executable(audiopanel_test
    tests/audiopanel_test.cpp
    src/audiopanel.cpp
    src/audioloader.cpp
    src/pcmsource.cpp
    src/audioplayer.cpp
    src/waveformview.cpp
    src/cutlist.cpp
    src/mp3audio.cpp
    src/minimp3.cpp
    src/tagutil.cpp
  )
  target_compile_definitions(audiopanel_test PRIVATE QT_NO_KEYWORDS)
  target_compile_options(audiopanel_test PRIVATE -Wall -Wextra)
  target_link_libraries(audiopanel_test PRIVATE Qt6::Widgets Qt6::Multimedia Qt6::Test PkgConfig::TAGLIB)

  add_executable(cutsaver_test
    tests/cutsaver_test.cpp
    src/cutsaver.cpp
    src/mp3audio.cpp
    src/tagdocument.cpp
    src/tagutil.cpp
  )
  target_compile_definitions(cutsaver_test PRIVATE QT_NO_KEYWORDS)
  target_compile_options(cutsaver_test PRIVATE -Wall -Wextra)
  target_link_libraries(cutsaver_test PRIVATE Qt6::Gui PkgConfig::TAGLIB)
endif()
