if(NOT DEFINED MGL3D_PUBLIC_INCLUDE_DIR)
    message(FATAL_ERROR "MGL3D_PUBLIC_INCLUDE_DIR is required")
endif()

file(GLOB_RECURSE public_headers "${MGL3D_PUBLIC_INCLUDE_DIR}/*.hpp")
if(NOT public_headers)
    message(FATAL_ERROR "No MGL3D public headers were found")
endif()

set(forbidden_tokens
    "GLFW/"
    "glad/"
    "GLES3/"
    "emscripten/"
    "cgltf"
    "miniaudio"
    "stb_"
    "ktx.h"
)

foreach(header IN LISTS public_headers)
    file(READ "${header}" content)
    foreach(token IN LISTS forbidden_tokens)
        string(FIND "${content}" "${token}" position)
        if(NOT position EQUAL -1)
            message(FATAL_ERROR "Forbidden backend token '${token}' found in ${header}")
        endif()
    endforeach()
endforeach()

message(STATUS "MGL3D public headers contain no forbidden backend types/includes")

