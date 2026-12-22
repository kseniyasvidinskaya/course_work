cmake_minimum_required(VERSION 3.16)

project(ProductReferenceSystem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)


if (MSVC)
    add_compile_options(/utf-8)
endif()

find_package(FLTK REQUIRED)

add_executable(product_reference
    main.cpp
    services.cpp
    auth.cpp
)

target_include_directories(product_reference PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

if (TARGET fltk::fltk)
    target_link_libraries(product_reference PRIVATE fltk::fltk)
elseif (TARGET FLTK::FLTK)
    target_link_libraries(product_reference PRIVATE FLTK::FLTK)
else()
    target_include_directories(product_reference PRIVATE
        ${FLTK_INCLUDE_DIRS}
        ${FLTK_INCLUDE_DIR}
    )
    target_link_libraries(product_reference PRIVATE ${FLTK_LIBRARIES})
endif()
target_link_libraries(product_reference PRIVATE crypt)

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
    target_link_libraries(product_reference PRIVATE stdc++fs)
endif()


