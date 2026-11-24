# Install-time script: writes README.txt next to the installed executable.
# README = packaging/README.txt with the platform's "running the game" section inserted (Windows: CRLF).
set(dir $ENV{DESTDIR}${CMAKE_INSTALL_PREFIX})
file(READ ${TERRA_PACKAGING}/README.txt text)
file(READ ${TERRA_PACKAGING}/running-${TERRA_PLATFORM}.txt running)
string(REPLACE "@RUNNING@\n" "${running}" text "${text}")
string(REPLACE "@VERSION@" "${TERRA_VERSION}" text "${text}")
if(TERRA_PLATFORM STREQUAL linux)
  # Oldest glibc the binary accepts: the highest GLIBC_x.y symbol version it references
  execute_process(COMMAND sh -c "objdump -T ${dir}/TerraPrimordia | grep -o 'GLIBC_[0-9.]*' | sort -V | tail -1 | cut -d_ -f2"
                  OUTPUT_VARIABLE glibc OUTPUT_STRIP_TRAILING_WHITESPACE)
  string(REPLACE "@GLIBC@" "${glibc}" text "${text}")
else()
  string(REPLACE "\n" "\r\n" text "${text}")
endif()
file(WRITE ${dir}/README.txt "${text}")
