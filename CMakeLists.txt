cmake_minimum_required(VERSION 3.24)

# Same CommonLib setup as our DiabloRim / TamrielBestiary builds.
option(CommonLibSSE_POSH_GENERATION "Generate .posh.d.ts type definition file" OFF)
option(CommonLibSSE_TESTING "Build tests" OFF)
set(CommonLibSSE_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(CreatureTraits VERSION 0.17.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(fmt CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_path(RAPIDCSV_INCLUDE_DIRS "rapidcsv.h")

include(FetchContent)
FetchContent_Declare(
    CommonLibSSE
    GIT_REPOSITORY https://github.com/alandtse/CommonLibVR.git
    GIT_TAG 0e167dd4c3981d586a53953e2c1a608e2c4ccedf
)
FetchContent_MakeAvailable(CommonLibSSE)

set(SOURCES
    src/PCH.h
    src/WeaponDump.h src/WeaponDump.cpp
    src/Traits.h src/Traits.cpp
    src/Apply.h src/Apply.cpp
    src/Weapons.h src/Weapons.cpp
    src/DamageHook.h src/DamageHook.cpp
    src/RangedProbe.h src/RangedProbe.cpp
    src/SilverAmmo.h src/SilverAmmo.cpp
    src/main.cpp
)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_definitions(${PROJECT_NAME} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(${PROJECT_NAME} PRIVATE /utf-8 /permissive- /Zc:__cplusplus /Zc:preprocessor /MP /wd4100 /wd4201 /wd4324 /Zi)
target_link_options(${PROJECT_NAME} PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_include_directories(${PROJECT_NAME} PRIVATE src ${RAPIDCSV_INCLUDE_DIRS})

target_link_libraries(${PROJECT_NAME} PRIVATE
    CommonLibSSE::CommonLibSSE
    nlohmann_json::nlohmann_json
    fmt::fmt
    spdlog::spdlog
)
