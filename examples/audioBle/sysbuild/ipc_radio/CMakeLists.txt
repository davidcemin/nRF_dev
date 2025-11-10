# Network Core CMake configuration
cmake_minimum_required(VERSION 3.20.0)

# Workaround for libmetal CMake version issue
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(ipc_radio)
