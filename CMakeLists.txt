cmake_minimum_required(VERSION 3.28)
project(MAAMatcherBenchmark LANGUAGES C CXX)

set(MAA_SOURCE_DIR "" CACHE PATH "Path to MaaAssistantArknights source")
if(NOT MAA_SOURCE_DIR)
    message(FATAL_ERROR "MAA_SOURCE_DIR is required")
endif()

set(BUILD_WPF_GUI OFF CACHE BOOL "" FORCE)
set(BUILD_DEBUG_DEMO OFF CACHE BOOL "" FORCE)
set(BUILD_RESOURCE_UPDATER OFF CACHE BOOL "" FORCE)
set(INSTALL_RESOURCE OFF CACHE BOOL "" FORCE)
set(INSTALL_PYTHON OFF CACHE BOOL "" FORCE)
add_subdirectory("${MAA_SOURCE_DIR}" maa)

function(add_maa_benchmark target)
    add_executable(${target} "src/${target}.cpp")
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_include_directories(${target} PRIVATE
        "${MAA_SOURCE_DIR}/src/MaaCore"
        "${MAA_SOURCE_DIR}/include"
        "${MAA_SOURCE_DIR}/src/MaaUtils/include"
        "${MAA_SOURCE_DIR}/3rdparty/include")
    target_link_libraries(${target} PRIVATE MaaCore ${OpenCV_LIBS})
endfunction()

add_maa_benchmark(vision_baseline)
add_maa_benchmark(actual_task_benchmark)
add_maa_benchmark(matcher_regression)
add_maa_benchmark(roguelike_benchmark)
target_compile_definitions(matcher_regression PRIVATE $<$<CONFIG:Debug>:ASST_DEBUG>)
