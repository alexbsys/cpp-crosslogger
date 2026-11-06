# installed crosslogger found with find_package, inproc mode
cmake_minimum_required(VERSION 3.10)
project(consumer_package CXX)

find_package(crosslogger CONFIG REQUIRED)

add_executable(consumer_package ../main_inproc.cc)
target_link_libraries(consumer_package PRIVATE crosslogger::crosslogger)

enable_testing()
add_test(NAME consumer_package COMMAND consumer_package)
