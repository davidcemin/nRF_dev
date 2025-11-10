# Network Core CMakeLists.txt overlay for hci_ipc
# Workaround for libmetal CMake version issue

# Set minimum CMake policy version to avoid libmetal error
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Include the original hci_ipc CMakeLists.txt
include(/opt/nordic/ncs/v2.9.2/zephyr/samples/bluetooth/hci_ipc/CMakeLists.txt)
