cmake_minimum_required(VERSION 3.16)
project(imgconv C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(imgconv main.c)

if(UNIX AND NOT APPLE)
	target_link_libraries(imgconv PRIVATE m)
endif()
