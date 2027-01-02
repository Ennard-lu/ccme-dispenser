add_executable(ccme-fmc
    fmc_controller.cpp
    main.cpp
)

target_include_directories(ccme-fmc PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/3rdparty/FMC_Controler/include
)

target_link_libraries(ccme-fmc PRIVATE
    SDBusCpp::sdbus-c++
    ccme-config
    fmc4030_sdk
)

# libFMC4030_2009_1.so is installed to <prefix>/lib/ccme-dispenser, while the
# executable lives in <prefix>/bin. Add a relative RPATH so ccme-fmc can load
# the SDK library without requiring LD_LIBRARY_PATH.
set_target_properties(ccme-fmc PROPERTIES
    BUILD_RPATH "${CMAKE_SOURCE_DIR}/3rdparty/FMC_Controler/lib"
    INSTALL_RPATH "$ORIGIN/../lib/ccme-dispenser"
)
