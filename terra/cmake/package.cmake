# Release archives (cpack): the executable, README.txt, LICENSE.txt (+ THIRD-PARTY-NOTICES.txt on Windows), nothing
# else.
#   dist/TerraPrimordia-vX.Y.Z-windows-x64.zip   dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz
# install() lists everything a player gets. Never add sources or dev files here.
if(WIN32)
  set(TERRA_PLATFORM windows)
  set(CPACK_GENERATOR ZIP)
else()
  set(TERRA_PLATFORM linux)
  set(CPACK_GENERATOR TGZ)
endif()

install(TARGETS TerraPrimordia RUNTIME DESTINATION .)
install(FILES ${CMAKE_SOURCE_DIR}/../LICENSE DESTINATION . RENAME LICENSE.txt)  # MIT: the notice goes with every copy
if(WIN32)  # the .exe embeds the mingw-w64 runtime and winpthreads, whose licences require their notices
  install(FILES packaging/third-party-windows.txt DESTINATION . RENAME THIRD-PARTY-NOTICES.txt)
endif()
install(CODE "
  set(TERRA_VERSION v${PROJECT_VERSION})
  set(TERRA_PLATFORM ${TERRA_PLATFORM})
  set(TERRA_PACKAGING ${CMAKE_SOURCE_DIR}/packaging)
  include(${CMAKE_SOURCE_DIR}/cmake/readme.cmake)
")

set(CPACK_PACKAGE_FILE_NAME TerraPrimordia-v${PROJECT_VERSION}-${TERRA_PLATFORM}-x64)
set(CPACK_PACKAGE_DIRECTORY ${CMAKE_SOURCE_DIR}/dist)
set(CPACK_STRIP_FILES ON)
set(CPACK_POST_BUILD_SCRIPTS ${CMAKE_SOURCE_DIR}/cmake/package-post.cmake)
include(CPack)
