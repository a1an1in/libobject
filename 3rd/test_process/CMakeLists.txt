project(test-process)

file(GLOB MOUDLE_HEADERS
    "*.h"
)

file(GLOB MOUDLE_SOURCES
    "*.c"
)

file(GLOB MOUDLE_SRC
    ${MOUDLE_HEADERS}
    ${MOUDLE_SOURCES}
)

add_executable(${PROJECT_NAME} ${MOUDLE_SRC})

# 添加库搜索路径 - 使用 target_link_directories 更精确
target_link_directories(${PROJECT_NAME} PRIVATE ${CMAKE_INSTALL_PREFIX}/lib)

target_link_libraries(${PROJECT_NAME} -Wl,--no-as-needed -lattacher-builtin -Wl,--as-needed dl pthread)

# 让 test-process 在 sysroot 内直接运行时能找到 libattacher-builtin.so
set_target_properties(${PROJECT_NAME} PROPERTIES
    BUILD_RPATH "${CMAKE_INSTALL_PREFIX}/lib"
    INSTALL_RPATH "$ORIGIN/../lib")


