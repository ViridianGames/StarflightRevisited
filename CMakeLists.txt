cmake_minimum_required(VERSION 3.15)

# Use dynamic runtime library (/MD for Release, /MDd for Debug) to match raylib
if(MSVC OR MSVC_IDE)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

project("Starflight Revisited" VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ============================================================================
# Compiler flags (your original settings)
# ============================================================================
if(MSVC)
    add_compile_options(/wd4244 /wd4305)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/W3)
#    add_compile_options($<$<CONFIG:Debug>:/ZI>)
#    add_link_options($<$<CONFIG:Debug>:/INCREMENTAL>)
#    add_compile_options($<$<CONFIG:Release>:/Ox>)
#    add_link_options($<$<CONFIG:Release>:/LTCG /OPT:REF)
    add_compile_definitions($<$<CONFIG:Release>:NDEBUG>)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Wno-conversion)
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
        add_compile_options(-O3 -flto)
        add_link_options(-flto -s)
    endif()
    add_compile_definitions($<$<CONFIG:Release>:NDEBUG>)
endif()

# ============================================================================
# Geist Framework (Local)
# ============================================================================
set(GEIST_DIR ${CMAKE_SOURCE_DIR}/Geist)

# Raylib
set(RAYLIB_INCLUDE_DIR ${GEIST_DIR}/ThirdParty/raylib/include)
set(RAYLIB_EXTERNAL_INCLUDE ${GEIST_DIR}/ThirdParty/raylib/external/include)

if(WIN32)
    set(RAYLIB_LIBRARY ${GEIST_DIR}/ThirdParty/raylib/lib/raylib.lib)
else()
    set(RAYLIB_LIBRARY ${GEIST_DIR}/ThirdParty/raylib/lib/libraylib.a)
endif()

add_library(raylib STATIC IMPORTED)
set_target_properties(raylib PROPERTIES
        IMPORTED_LOCATION ${RAYLIB_LIBRARY}
        INTERFACE_INCLUDE_DIRECTORIES "${RAYLIB_INCLUDE_DIR};${RAYLIB_EXTERNAL_INCLUDE}"
)

# Lua
set(LUA_SOURCES
        ${GEIST_DIR}/ThirdParty/lua/src/lapi.c
        ${GEIST_DIR}/ThirdParty/lua/src/lcode.c
        ${GEIST_DIR}/ThirdParty/lua/src/lctype.c
        ${GEIST_DIR}/ThirdParty/lua/src/ldebug.c
        ${GEIST_DIR}/ThirdParty/lua/src/ldo.c
        ${GEIST_DIR}/ThirdParty/lua/src/ldump.c
        ${GEIST_DIR}/ThirdParty/lua/src/lfunc.c
        ${GEIST_DIR}/ThirdParty/lua/src/lgc.c
        ${GEIST_DIR}/ThirdParty/lua/src/llex.c
        ${GEIST_DIR}/ThirdParty/lua/src/lmem.c
        ${GEIST_DIR}/ThirdParty/lua/src/lobject.c
        ${GEIST_DIR}/ThirdParty/lua/src/lopcodes.c
        ${GEIST_DIR}/ThirdParty/lua/src/lparser.c
        ${GEIST_DIR}/ThirdParty/lua/src/lstate.c
        ${GEIST_DIR}/ThirdParty/lua/src/lstring.c
        ${GEIST_DIR}/ThirdParty/lua/src/ltable.c
        ${GEIST_DIR}/ThirdParty/lua/src/ltm.c
        ${GEIST_DIR}/ThirdParty/lua/src/lundump.c
        ${GEIST_DIR}/ThirdParty/lua/src/lvm.c
        ${GEIST_DIR}/ThirdParty/lua/src/lzio.c
        ${GEIST_DIR}/ThirdParty/lua/src/lauxlib.c
        ${GEIST_DIR}/ThirdParty/lua/src/lbaselib.c
        ${GEIST_DIR}/ThirdParty/lua/src/lcorolib.c
        ${GEIST_DIR}/ThirdParty/lua/src/ldblib.c
        ${GEIST_DIR}/ThirdParty/lua/src/liolib.c
        ${GEIST_DIR}/ThirdParty/lua/src/lmathlib.c
        ${GEIST_DIR}/ThirdParty/lua/src/loslib.c
        ${GEIST_DIR}/ThirdParty/lua/src/lstrlib.c
        ${GEIST_DIR}/ThirdParty/lua/src/ltablib.c
        ${GEIST_DIR}/ThirdParty/lua/src/linit.c
        ${GEIST_DIR}/ThirdParty/lua/src/loadlib.c
        ${GEIST_DIR}/ThirdParty/lua/src/lutf8lib.c
)

add_library(lua STATIC ${LUA_SOURCES})
target_include_directories(lua PUBLIC ${GEIST_DIR}/ThirdParty/lua/src)
target_compile_definitions(lua PRIVATE LUA_COMPAT_5_3)
if(WIN32)
    target_compile_definitions(lua PRIVATE LUA_BUILD_AS_DLL)
endif()

if(MSVC)
    set_property(TARGET lua PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

# ============================================================================
# Geist Sources
# ============================================================================
set(GEIST_SOURCES
        ${GEIST_DIR}/Source/BaseUnits.cpp
        ${GEIST_DIR}/Source/Config.cpp
        ${GEIST_DIR}/Source/Engine.cpp
        ${GEIST_DIR}/Source/Globals.cpp
        ${GEIST_DIR}/Source/Gui.cpp
        ${GEIST_DIR}/Source/GuiElements.cpp
        ${GEIST_DIR}/Source/GuiManager.cpp
        ${GEIST_DIR}/Source/InputSystem.cpp
        ${GEIST_DIR}/Source/IO.cpp
        ${GEIST_DIR}/Source/Logging.cpp
        ${GEIST_DIR}/Source/ParticleSystem.cpp
        ${GEIST_DIR}/Source/Primitives.cpp
        ${GEIST_DIR}/Source/RaylibModel.cpp
        ${GEIST_DIR}/Source/ResourceManager.cpp
        ${GEIST_DIR}/Source/RNG.cpp
        ${GEIST_DIR}/Source/ScriptingSystem.cpp
        ${GEIST_DIR}/Source/SoundSystem.cpp
        ${GEIST_DIR}/Source/StateMachine.cpp
        ${GEIST_DIR}/Source/TooltipSystem.cpp
)

# ============================================================================
# Project Sources
# ============================================================================
set(PROJECT_SOURCES
        Source/ArtState.cpp
        Source/Bank.cpp
        Source/BankState.cpp
        Source/CrewAssignmentState.cpp
        Source/GameGlobals.cpp
        Source/GameMenu.cpp
        Source/Main.cpp
        Source/MainMenuState.cpp
        Source/ObjectTreeState.cpp
        Source/OperationsState.cpp
        Source/PersonnelState.cpp
        Source/PixelScreen.cpp
        Source/PreflightState.cpp
        Source/PlanetGenerator.cpp
        Source/PlanetScanState.cpp
        Source/RoomState.cpp
        Source/SaveGame.cpp
        Source/ShipConfigState.cpp
        Source/StarflightArt.cpp
        Source/StarflightData.cpp
        Source/StarflightFields.cpp
        Source/StarportState.cpp
        Source/TitleState.cpp
        Source/TradeDepotState.cpp
        Source/WarningState.cpp
)

# Standalone tool: parse STARA/STARB and dump/generate planets
add_executable(dump_planets
        Source/tools/dump_planets.cpp
        Source/StarflightData.cpp
        Source/PlanetGenerator.cpp
)
target_include_directories(dump_planets PRIVATE ${CMAKE_SOURCE_DIR}/Source)
set_target_properties(dump_planets PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
)

# Standalone tool: print the INSTANCE object tree and check its layout
add_executable(dump_instances
        Source/tools/dump_instances.cpp
        Source/StarflightData.cpp
        Source/StarflightFields.cpp
)
target_include_directories(dump_instances PRIVATE ${CMAKE_SOURCE_DIR}/Source)
set_target_properties(dump_instances PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
)

add_executable(dump_art
        Source/tools/dump_art.cpp
        Source/StarflightArt.cpp
        Source/StarflightData.cpp
        Source/StarflightFields.cpp
)
target_include_directories(dump_art PRIVATE ${CMAKE_SOURCE_DIR}/Source)
set_target_properties(dump_art PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
)

add_executable(save_tool
        Source/tools/save_tool.cpp
        Source/SaveGame.cpp
        Source/StarflightData.cpp
)
target_include_directories(save_tool PRIVATE ${CMAKE_SOURCE_DIR}/Source)
set_target_properties(save_tool PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/Redist"
)

# ============================================================================
# Executable
# ============================================================================
add_executable(StarflightRevisited WIN32
        ${GEIST_SOURCES}
        ${PROJECT_SOURCES}
        $<$<PLATFORM_ID:Windows>:Source/starflightrevisited.rc>
)

target_include_directories(StarflightRevisited PRIVATE
        ${GEIST_DIR}/Source
        ${GEIST_DIR}/ThirdParty/nlohmann
        ${RAYLIB_EXTERNAL_INCLUDE}
)

target_link_libraries(StarflightRevisited PRIVATE raylib lua)

if(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(StarflightRevisited PRIVATE
            ${X11_LIBRARIES}
            X11::Xrandr
            X11::Xi
            X11::Xinerama
            X11::Xcursor
            pthread dl m
    )
elseif(WIN32)
    target_link_libraries(StarflightRevisited PRIVATE winmm)
    set_target_properties(StarflightRevisited PROPERTIES LINK_FLAGS "/ENTRY:mainCRTStartup")
endif()

# Build config definitions
target_compile_definitions(StarflightRevisited PRIVATE
        $<$<CONFIG:Debug>:DEBUG_MODE>
        $<$<CONFIG:Release>:RELEASE_MODE>
)

# Redist setup
set(REDIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Redist")

set_target_properties(StarflightRevisited PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${REDIST_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${REDIST_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${REDIST_DIR}"
)

if(WIN32)
    set_target_properties(StarflightRevisited PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${REDIST_DIR}")
else()
    set_target_properties(StarflightRevisited PROPERTIES
            OUTPUT_NAME_DEBUG "starflightrevisited_debug"
            OUTPUT_NAME_RELEASE "starflightrevisited"
    )
endif()

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT StarflightRevisited)