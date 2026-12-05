macro (set_cmake_evironment_variable)
    SET (BUILD_EXTERNAL_ARGS -DPLATFORM=${PLATFORM} -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX})
    SET (EXECUTABLE_OUTPUT_PATH ${CMAKE_INSTALL_PREFIX}/bin)
    SET (LIBRARY_OUTPUT_PATH ${CMAKE_INSTALL_PREFIX}/lib)

    IF (NOT DEFINED MODULE_UI)
        SET (MODULE_UI "on")
    ENDIF ()

    # UI 依赖的 SDL2/SDL2_ttf 随仓库提供，避免依赖系统安装。
    SET (SDL2_ROOT "${PROJECT_SOURCE_DIR}/3rd/SDL2/x86_64-w64-mingw32")
    IF (EXISTS "${SDL2_ROOT}/include/SDL2/SDL.h")
        INCLUDE_DIRECTORIES("${SDL2_ROOT}/include")
        LINK_DIRECTORIES("${SDL2_ROOT}/lib")
        SET (SDL2_AVAILABLE 1)
        MESSAGE("-- SDL2 root: ${SDL2_ROOT}")
    ELSE ()
        SET (SDL2_AVAILABLE 0)
        MESSAGE(WARNING "SDL2 not found under 3rd/SDL2, ui module will be skipped")
    ENDIF ()

    SET (ExternalLibs ${ExternalLibs} 
        -Wl,--whole-archive
            object-tests
            object-mockery
            object-upgrader
            object-node 
            object-archive
            object-compress
            object-scripts 
            object-stub 
            # object-db 
            object-net
            object-concurrent
            object-crypto
            object-encoding
            object-argument
            object-core
        )

    # 把 UI 静态库也链进 xtools，这样可以直接用
    # xtools mockery button / label / sdl_window 等方式跑 demo。
    IF (MODULE_UI AND SDL2_AVAILABLE)
        SET (ExternalLibs ${ExternalLibs} object-ui)
    ENDIF ()

    SET (ExternalLibs ${ExternalLibs}
        -Wl,--no-whole-archive
        ws2_32
        wsock32
        regex
        # api-ms-win-crt-stdio-l1-1-0
        # ucrtbased
        # cmt
        # ucrt
        # mysqlclient
        # python3.8
        # crypto 
        dl 
        pthread 
        # m 
        # msvcrt
        z
        bz2
        lzma
        )

    IF (MODULE_UI AND SDL2_AVAILABLE)
        SET (ExternalLibs ${ExternalLibs} SDL2_ttf SDL2)
    ENDIF ()
endmacro()

macro (display_windows_platform_configs)
    message("-- EXECUTABLE_OUTPUT_PATH: ${EXECUTABLE_OUTPUT_PATH}")
    message("-- LIBRARY_OUTPUT_PATH: ${LIBRARY_OUTPUT_PATH}")
    message("-- CMAKE_INSTALL_PREFIX: ${CMAKE_INSTALL_PREFIX}")
    message("-- LINK_DIRECTORIES: ${LINK_DIRECTORIES}")
endmacro()

macro (add_module_lists)
    SET (module_lists "")

    IF (NOT DEFINED MODULE_UI)
        SET (MODULE_UI "on")
    ENDIF ()

    list(APPEND module_lists "3rd/regex")
    list(APPEND module_lists "3rd/windows-dl")
    list(APPEND module_lists "src/core")
    list(APPEND module_lists "src/scripts")
    list(APPEND module_lists "src/argument")
    list(APPEND module_lists "src/mockery")
    list(APPEND module_lists "src/concurrent")
    list(APPEND module_lists "src/stub")
    list(APPEND module_lists "src/encoding")
    list(APPEND module_lists "src/crypto")
    list(APPEND module_lists "src/net")
    list(APPEND module_lists "src/node")
    list(APPEND module_lists "src/upgrader")
    list(APPEND module_lists "src/archive")
    list(APPEND module_lists "src/compress")
    IF (MODULE_UI AND SDL2_AVAILABLE)
        list(APPEND module_lists "src/ui")
        MESSAGE("-- ui module enabled")
    ELSE ()
        MESSAGE("-- ui module disabled")
    ENDIF ()
    list(APPEND module_lists "tests")
    list(APPEND module_lists "src/.")
    list(APPEND module_lists "3rd/attacher-builtin")
    list(APPEND module_lists "3rd/http_plugin_test")
    list(APPEND module_lists "3rd/http_plugin_range")
    add_subdirectories("${module_lists}")
endmacro()

# add compile paramater 
macro (add_compiling_options)
    add_definitions(-DDEBUG)
    add_definitions(-O0 -g)
    add_definitions(-fPIC)
    #add_definitions(-Wl,--no-whole-archive)
    #add_definitions(-Wl,--whole-archive)
    add_definitions(-Wall)
    add_definitions(-Wno-return-type)
    add_definitions(-Wno-unused-variable)
    add_definitions(-Wno-unused-but-set-variable)
    add_definitions(-Wno-unused-function)
    add_definitions(-Wno-sometimes-uninitialized)
    add_definitions(-Wno-char-subscripts)
    add_definitions(-Wno-sometimes-uninitialized)
    add_definitions(-Wno-unused-label)
    add_definitions(-Wno-uninitialized)
    add_definitions(-Wno-int-conversion)
    add_definitions(-Wno-implicit-function-declaration)
    add_definitions(-Wno-nullability-completeness)
    add_definitions(-Wno-expansion-to-defined)
    add_definitions(-Wno-deprecated-declarations)
    add_definitions(-Wno-pointer-sign)
    add_definitions(-Wno-incompatible-pointer-types)
    add_definitions(-Wno-pointer-to-int-cast)
    add_definitions(-Wno-address-of-packed-member)
    add_definitions(-Wno-int-to-pointer-cast)
    
endmacro()