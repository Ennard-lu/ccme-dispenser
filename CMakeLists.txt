cmake_minimum_required(VERSION 3.25)
project(ccme-dispenser
    VERSION 0.1.0
    LANGUAGES CXX
    DESCRIPTION "CCME Automated Solution Dispenser"
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Compiler flags
add_compile_options(-Wall -Wextra -Wpedantic)

# ──────────────────────────────────────────────
# Configurable options
# ──────────────────────────────────────────────

# Pump 0 options
set(CCME_PUMP0_PWM_PATH "/sys/class/pwm/pwmchip5" CACHE STRING "Pump 0 PWM device path")
set(CCME_PUMP0_PWM_CHANNEL 0 CACHE STRING "Pump 0 PWM channel index")
set(CCME_PUMP0_GPIO_DIR_PIN 131 CACHE STRING "Pump 0 GPIO direction pin")
set(CCME_PUMP0_DIR_ACTIVE_LEVEL 0 CACHE STRING "Pump 0 direction GPIO level while running (0 or 1)")
set(CCME_PUMP0_FLOW_RATE 5.39 CACHE STRING "Pump 0 flow rate (ml/s)")
set(CCME_PUMP0_PWM_PERIOD_US 60000 CACHE STRING "Pump 0 PWM period (ns)")

# Pump 1 options
set(CCME_PUMP1_PWM_PATH "/sys/class/pwm/pwmchip3" CACHE STRING "Pump 1 PWM device path")
set(CCME_PUMP1_PWM_CHANNEL 0 CACHE STRING "Pump 1 PWM channel index")
set(CCME_PUMP1_GPIO_DIR_PIN 134 CACHE STRING "Pump 1 GPIO direction pin")
set(CCME_PUMP1_DIR_ACTIVE_LEVEL 1 CACHE STRING "Pump 1 direction GPIO level while running (0 or 1)")
set(CCME_PUMP1_FLOW_RATE 5.39 CACHE STRING "Pump 1 flow rate (ml/s)")
set(CCME_PUMP1_PWM_PERIOD_US 60000 CACHE STRING "Pump 1 PWM period (ns)")

# Stirrer options
set(CCME_STIRRER_SERIAL_PORT "/dev/ttyACM0" CACHE STRING "Serial port device path")
set(CCME_STIRRER_BAUD_RATE 9600 CACHE STRING "Serial port baud rate")

# Camera options
set(CCME_CAMERA_STREAM_URL "tcp://127.0.0.1:7778" CACHE STRING "GStreamer video pipeline")

# Cloud vision options (DeepSeek official API, OpenAI-compatible)
set(CCME_AI_API_URL "https://api.deepseek.com/chat/completions" CACHE STRING
    "OpenAI-compatible chat completions endpoint (base URL also accepted)")
set(CCME_AI_API_KEY "" CACHE STRING
    "API key fallback; prefer CCME_AI_API_KEY or DEEPSEEK_API_KEY env")
set(CCME_AI_MODEL "deepseek-flash" CACHE STRING
    "Vision-capable model name (deepseek-flash = DeepSeek-V4.1-Flash-1214)")
set(CCME_AI_TIMEOUT_SEC 30 CACHE STRING
    "Cloud vision HTTP timeout (s)")
set(CCME_AI_MAX_TOKENS 300 CACHE STRING
    "Cloud vision maximum response tokens")
set(CCME_AI_FRAME_COUNT 3 CACHE STRING
    "Number of frames sent to the cloud model per check")
set(CCME_AI_JPEG_QUALITY 85 CACHE STRING
    "JPEG quality of uploaded frames (0-100)")
set(CCME_AI_IMAGE_MAX_SIDE 1024 CACHE STRING
    "Longest image side before upload, 0 disables resizing")
set(CCME_AI_PROMPT "" CACHE STRING
    "Extra instructions appended to the prompt loaded from the prompt file")
set(CCME_AI_DISABLE_THINKING ON CACHE BOOL
    "Send thinking.type=disabled (recommended for DeepSeek V4.1 Flash / Doubao)")
if(CCME_AI_DISABLE_THINKING)
    set(CCME_AI_DISABLE_THINKING_VALUE 1)
else()
    set(CCME_AI_DISABLE_THINKING_VALUE 0)
endif()

# Dissolution workflow options
set(CCME_DISSOLUTION_TIMEOUT_SEC 3600 CACHE STRING
    "Maximum time to wait for dissolution (s, 0 = no timeout)")
set(CCME_DISSOLUTION_CHECK_INTERVAL_SEC 180 CACHE STRING
    "Interval between AI dissolution checks during stirring (s)")

# FMC options
set(CCME_FMC_CONTROLLER_IP "192.168.0.30" CACHE STRING "FMC4030 controller IP address")
set(CCME_FMC_CONTROLLER_PORT 8088 CACHE STRING "FMC4030 controller port")
set(CCME_FMC_CARD_ID 0 CACHE STRING "FMC4030 card ID")

# Web options
set(CCME_WEB_HTTP_PORT 8080 CACHE STRING "HTTP server port")
set(CCME_WEB_LISTEN_ADDRESS "0.0.0.0" CACHE STRING "HTTP server listen address")
set(CCME_WEB_MPEGTS_URL "tcp://127.0.0.1:7777" CACHE STRING
    "MPEG-TS stream URL used by the web video endpoints")

# Vial matrix values are read at runtime from config/ccme.json (or
# CCME_CONFIG_PATH); see docs/config.md. No rebuild is needed to change them.

# ──────────────────────────────────────────────
# Third-party dependencies (git submodules)
# ──────────────────────────────────────────────

# sdbus-c++
set(SDBUSCPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SDBUSCPP_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(SDBUSCPP_INSTALL OFF CACHE BOOL "" FORCE)
set(SDBUSCPP_BUILD_LIBSYSTEMD OFF CACHE BOOL "" FORCE)
add_subdirectory(3rdparty/sdbus-cpp)

# nlohmann/json
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
add_subdirectory(3rdparty/json)

# cpp-httplib (header-only HTTP server)
set(HTTPLIB_TEST OFF CACHE BOOL "" FORCE)
set(HTTPLIB_INSTALL OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(3rdparty/cpp-httplib)

find_package(Threads REQUIRED)

# ──────────────────────────────────────────────
# FMC4030 SDK
# ──────────────────────────────────────────────

add_library(fmc4030_sdk SHARED IMPORTED)
set_target_properties(fmc4030_sdk PROPERTIES
    IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/3rdparty/FMC_Controler/lib/libFMC4030_2009_1.so"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/3rdparty/FMC_Controler/include"
)

# ──────────────────────────────────────────────
# Generate compile definitions from options
# ──────────────────────────────────────────────

add_compile_definitions(
    CCME_PUMP0_PWM_PATH="${CCME_PUMP0_PWM_PATH}"
    CCME_PUMP0_PWM_CHANNEL=${CCME_PUMP0_PWM_CHANNEL}
    CCME_PUMP0_GPIO_DIR_PIN=${CCME_PUMP0_GPIO_DIR_PIN}
    CCME_PUMP0_DIR_ACTIVE_LEVEL=${CCME_PUMP0_DIR_ACTIVE_LEVEL}
    CCME_PUMP0_FLOW_RATE=${CCME_PUMP0_FLOW_RATE}
    CCME_PUMP0_PWM_PERIOD_US=${CCME_PUMP0_PWM_PERIOD_US}
    CCME_PUMP1_PWM_PATH="${CCME_PUMP1_PWM_PATH}"
    CCME_PUMP1_PWM_CHANNEL=${CCME_PUMP1_PWM_CHANNEL}
    CCME_PUMP1_GPIO_DIR_PIN=${CCME_PUMP1_GPIO_DIR_PIN}
    CCME_PUMP1_DIR_ACTIVE_LEVEL=${CCME_PUMP1_DIR_ACTIVE_LEVEL}
    CCME_PUMP1_FLOW_RATE=${CCME_PUMP1_FLOW_RATE}
    CCME_PUMP1_PWM_PERIOD_US=${CCME_PUMP1_PWM_PERIOD_US}

    CCME_STIRRER_SERIAL_PORT="${CCME_STIRRER_SERIAL_PORT}"
    CCME_STIRRER_BAUD_RATE=${CCME_STIRRER_BAUD_RATE}

    CCME_CAMERA_STREAM_URL="${CCME_CAMERA_STREAM_URL}"

    CCME_AI_API_URL="${CCME_AI_API_URL}"
    CCME_AI_API_KEY="${CCME_AI_API_KEY}"
    CCME_AI_MODEL="${CCME_AI_MODEL}"
    CCME_AI_TIMEOUT_SEC=${CCME_AI_TIMEOUT_SEC}
    CCME_AI_MAX_TOKENS=${CCME_AI_MAX_TOKENS}
    CCME_AI_FRAME_COUNT=${CCME_AI_FRAME_COUNT}
    CCME_AI_JPEG_QUALITY=${CCME_AI_JPEG_QUALITY}
    CCME_AI_IMAGE_MAX_SIDE=${CCME_AI_IMAGE_MAX_SIDE}
    CCME_AI_PROMPT="${CCME_AI_PROMPT}"
    CCME_AI_DISABLE_THINKING=${CCME_AI_DISABLE_THINKING_VALUE}

    CCME_DISSOLUTION_TIMEOUT_SEC=${CCME_DISSOLUTION_TIMEOUT_SEC}
    CCME_DISSOLUTION_CHECK_INTERVAL_SEC=${CCME_DISSOLUTION_CHECK_INTERVAL_SEC}

    CCME_FMC_CONTROLLER_IP="${CCME_FMC_CONTROLLER_IP}"
    CCME_FMC_CONTROLLER_PORT=${CCME_FMC_CONTROLLER_PORT}
    CCME_FMC_CARD_ID=${CCME_FMC_CARD_ID}

    CCME_WEB_HTTP_PORT=${CCME_WEB_HTTP_PORT}
    CCME_WEB_LISTEN_ADDRESS="${CCME_WEB_LISTEN_ADDRESS}"
    CCME_WEB_MPEGTS_URL="${CCME_WEB_MPEGTS_URL}"
)

# ──────────────────────────────────────────────
# Subdirectories (modules)
# ──────────────────────────────────────────────

add_subdirectory(src/pump)
add_subdirectory(src/stirrer)
add_subdirectory(src/ai)
add_subdirectory(src/config)
add_subdirectory(src/camera)
add_subdirectory(src/fmc)
add_subdirectory(src/web)
add_subdirectory(src/orchestrator)

# ──────────────────────────────────────────────
# Install rules (split into backend / frontend components)
# Usage:
#   cmake --install build --component backend
#   cmake --install build --component frontend
#   cmake --install build                    # installs everything
# ──────────────────────────────────────────────

include(GNUInstallDirs)

set(CCME_INSTALL_FRONTEND_DIR "/var/www/ccme" CACHE STRING
    "Frontend install directory (relative to install prefix)")
set(CCME_INSTALL_NGINX_DIR "/nginx/sites-available" CACHE STRING
    "nginx config install directory (relative to install prefix)")
set(CCME_INSTALL_LIB_DIR "lib/ccme-dispenser" CACHE STRING
    "SDK library install directory (relative to install prefix)")

# ── backend component ─────────────────────────
install(TARGETS ccme-pump ccme-stirrer ccme-camera ccme-fmc ccme-web ccme-dispenser
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT backend
)

install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/start_services.sh
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    RENAME ccme-start
    COMPONENT backend
)

install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/gstreamer-stream.sh
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT backend
)

install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/start-ip.sh
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT backend
)

install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/setup-ssl.sh
    DESTINATION ${CMAKE_INSTALL_BINDIR}
    RENAME ccme-setup-ssl
    COMPONENT backend
)

install(FILES ${CMAKE_SOURCE_DIR}/3rdparty/FMC_Controler/lib/libFMC4030_2009_1.so
    DESTINATION ${CCME_INSTALL_LIB_DIR}
    COMPONENT backend
)

install(FILES ${CMAKE_SOURCE_DIR}/dbus/org.ccme.conf
    DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/dbus-1/system.d
    COMPONENT backend
)

# Runtime configuration. The services search this file at startup; changing it
# does not require recompilation, only a restart of the affected services.
install(FILES ${CMAKE_SOURCE_DIR}/config/ccme.json
    DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/ccme
    COMPONENT backend
)

install(FILES ${CMAKE_SOURCE_DIR}/config/ai_prompt.txt
    DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/ccme
    COMPONENT backend
)

# Detailed local HTTP API description used as the system prompt for the
# natural-language chat assistant.
install(FILES ${CMAKE_SOURCE_DIR}/docs/api_for_llm.md
    DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/ccme
    COMPONENT backend
)

# ── frontend component ────────────────────────
install(DIRECTORY ${CMAKE_SOURCE_DIR}/frontend/
    DESTINATION ${CCME_INSTALL_FRONTEND_DIR}
    COMPONENT frontend
    FILES_MATCHING PATTERN "*.html" PATTERN "*.css" PATTERN "*.js" PATTERN "*.png"
)

install(FILES ${CMAKE_SOURCE_DIR}/nginx/nginx.conf
    DESTINATION ${CCME_INSTALL_NGINX_DIR}
    RENAME ccme.conf
    COMPONENT frontend
)
