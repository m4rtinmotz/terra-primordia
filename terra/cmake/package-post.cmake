# cpack post-build: archives must not carry the builder's user name (Linux tar gets root/root, as in a
# distribution tarball). Runs on the archive in cpack's staging directory, before it is copied to dist/.
foreach(f ${CPACK_PACKAGE_FILES})
  if(f MATCHES "\\.tar\\.gz$")
    set(tmp ${CPACK_TOPLEVEL_DIRECTORY}/_untar)
    file(REMOVE_RECURSE ${tmp})
    file(MAKE_DIRECTORY ${tmp})
    execute_process(COMMAND tar xzf ${f} -C ${tmp} COMMAND_ERROR_IS_FATAL ANY)
    file(GLOB top RELATIVE ${tmp} ${tmp}/*)
    execute_process(COMMAND tar --owner=0 --group=0 --numeric-owner --sort=name -czf ${f} -C ${tmp} ${top}
                    COMMAND_ERROR_IS_FATAL ANY)
    file(REMOVE_RECURSE ${tmp})
  endif()
endforeach()
