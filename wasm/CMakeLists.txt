cmake_minimum_required(VERSION 3.16)
project(waterfish_wasm VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(WATERFISH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../engine ${CMAKE_CURRENT_BINARY_DIR}/engine_core)

add_executable(waterfish_wasm waterfish_wasm.cpp)
target_link_libraries(waterfish_wasm PRIVATE waterfish_core)

if(EMSCRIPTEN)
    set_target_properties(waterfish_wasm PROPERTIES
        OUTPUT_NAME "waterfish"
        SUFFIX ".js"
    )
    target_link_options(waterfish_wasm PRIVATE
        "-O3"
        "-sWASM=1"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMAXIMUM_MEMORY=268435456"
        "-sMODULARIZE=1"
        "-sEXPORT_NAME=createWaterfishModule"
        "-sENVIRONMENT=web,worker,node"
        "-sEXPORTED_FUNCTIONS=['_wf_init','_wf_command','_wf_load_nnue_memory','_wf_version','_malloc','_free']"
        "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','UTF8ToString','stringToUTF8','lengthBytesUTF8','HEAPU8']"
        "-sNO_EXIT_RUNTIME=1"
        "-sFORCE_FILESYSTEM=1"
    )
endif()
