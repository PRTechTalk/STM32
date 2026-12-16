# Standalone portable targets: no STM32 headers or generated paths required.
add_library(gc9a01_driver STATIC gc9a01.c)
target_include_directories(gc9a01_driver PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_compile_features(gc9a01_driver PUBLIC c_std_11)
add_library(gc9a01_eyes STATIC gc9a01_eyes.c)
target_link_libraries(gc9a01_eyes PUBLIC gc9a01_driver)
target_compile_features(gc9a01_eyes PUBLIC c_std_11)
# Pixel processing benefits from optimization even when the application is Debug.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(gc9a01_eyes PRIVATE -O2)
endif()
