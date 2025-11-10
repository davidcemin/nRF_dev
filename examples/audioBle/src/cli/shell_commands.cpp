#include "shell_commands.hpp"
#include "../net/wifi_mgr.h"
#include "../ble/ble_audio.hpp"
#include <zephyr/shell/shell.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>
#include <zephyr/net/net_if.h>
#include <stdlib.h>
#include <string.h>

LOG_MODULE_REGISTER(shell_cmds, LOG_LEVEL_INF);

// Global references to managers (set during init)
static RtpReceiver* g_rtp = nullptr;
static BleAudio* g_ble = nullptr;

// Connection status command (workaround for broken wifi status)
static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "=== Connection Status ===");
    
    // Check actual network interface instead of wifi_mgr state
    struct net_if *iface = net_if_get_default();
    if (iface && net_if_is_up(iface)) {
        // Check if we have an IPv4 address
        bool has_ip = false;
        char ip_str[NET_IPV4_ADDR_LEN];
        
        for (int i = 0; i < NET_IF_MAX_IPV4_ADDR; i++) {
            struct net_if_addr_ipv4 *if_addr = &iface->config.ip.ipv4->unicast[i];
            if (if_addr->ipv4.is_used) {
                net_addr_ntop(AF_INET, &if_addr->ipv4.address.in_addr, ip_str, sizeof(ip_str));
                shell_print(sh, "WiFi: Connected");
                shell_print(sh, "IP Address: %s", ip_str);
                has_ip = true;
                break;
            }
        }
        
        if (!has_ip) {
            shell_print(sh, "WiFi: Interface UP, waiting for IP...");
        }
    } else {
        shell_print(sh, "WiFi: Not connected");
    }
    
    if (g_rtp && g_rtp->isRunning()) {
        shell_print(sh, "RTP: Connected to %s:%u", g_rtp->getServerIp(), g_rtp->getServerPort());
    } else {
        shell_print(sh, "RTP: Stopped");
    }
    
    return 0;
}

// RTP start command
static int cmd_rtp_start(const struct shell *sh, size_t argc, char **argv)
{
    if (!g_rtp) {
        shell_error(sh, "RTP receiver not initialized");
        return -ENODEV;
    }

    // Check if WiFi is connected by looking at network interface
    struct net_if *iface = net_if_get_default();
    bool has_ip = false;
    
    if (iface && net_if_is_up(iface)) {
        for (int i = 0; i < NET_IF_MAX_IPV4_ADDR; i++) {
            struct net_if_addr_ipv4 *if_addr = &iface->config.ip.ipv4->unicast[i];
            if (if_addr->ipv4.is_used) {
                has_ip = true;
                break;
            }
        }
    }
    
    if (!has_ip) {
        shell_error(sh, "WiFi must be connected first (no IP address)");
        return -ENOTCONN;
    }

    // Require server IP and port arguments
    if (argc < 3) {
        shell_error(sh, "Usage: rtp start <server_ip> <port>");
        shell_print(sh, "Example: rtp start 192.168.86.100 5004");
        return -EINVAL;
    }

    const char* server_ip = argv[1];
    uint16_t port = static_cast<uint16_t>(atoi(argv[2]));

    if (port == 0) {
        shell_error(sh, "Invalid port number");
        return -EINVAL;
    }

    if (g_rtp->isRunning()) {
        shell_warn(sh, "RTP receiver already running (connected to %s:%u)", 
                   g_rtp->getServerIp(), g_rtp->getServerPort());
        return 0;
    }

    shell_print(sh, "Connecting to RTP server %s:%u...", server_ip, port);
    
    int ret = g_rtp->start(server_ip, port);
    if (ret < 0) {
        shell_error(sh, "Failed to connect to RTP server: %d", ret);
        return ret;
    }
    
    shell_print(sh, "RTP receiver started!");
    shell_print(sh, "Connected to: %s:%u", server_ip, port);
    
    return 0;
}

// RTP stop command
static int cmd_rtp_stop(const struct shell *sh, size_t argc, char **argv)
{
    if (!g_rtp) {
        shell_error(sh, "RTP receiver not initialized");
        return -ENODEV;
    }

    if (!g_rtp->isRunning()) {
        shell_warn(sh, "RTP receiver is not running");
        return 0;
    }

    shell_print(sh, "Stopping RTP receiver...");
    g_rtp->stop();
    shell_print(sh, "RTP receiver stopped");
    
    return 0;
}

// RTP status command
static int cmd_rtp_status(const struct shell *sh, size_t argc, char **argv)
{
    if (!g_rtp) {
        shell_error(sh, "RTP receiver not initialized");
        return -ENODEV;
    }

    if (g_rtp->isRunning()) {
        shell_print(sh, "RTP Receiver: Running");
        shell_print(sh, "Connected to: %s:%u", g_rtp->getServerIp(), g_rtp->getServerPort());
    } else {
        shell_print(sh, "RTP Receiver: Stopped");
    }
    
    return 0;
}

// Debug/test command
static int cmd_test_print(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    shell_print(sh, "=== Test Build Info ===");
    shell_print(sh, "Build: %s %s", __DATE__, __TIME__);
    
#ifdef CONFIG_WIFI_NRF70
    shell_print(sh, "CONFIG_WIFI_NRF70: ENABLED");
#else
    shell_print(sh, "CONFIG_WIFI_NRF70: DISABLED");
#endif

    // Check WiFi connection status
    if (wifi_mgr_is_connected()) {
        shell_print(sh, "WiFi: Connected");
        char ip[16];
        if (wifi_mgr_get_ip(ip, sizeof(ip)) == 0) {
            shell_print(sh, "IP: %s", ip);
        }
    } else {
        shell_print(sh, "WiFi: Not connected");
    }

    shell_print(sh, "Test complete");
    return 0;
}

// BLE scan command
static int cmd_ble_scan(const struct shell *sh, size_t argc, char **argv)
{
    if (!g_ble) {
        shell_error(sh, "BLE not initialized");
        return -ENODEV;
    }

    uint32_t timeout = 10;  // Default 10 seconds
    if (argc > 1) {
        timeout = static_cast<uint32_t>(atoi(argv[1]));
    }

    shell_print(sh, "Starting BLE scan for %u seconds...", timeout);
    int ret = g_ble->startScan(timeout);
    if (ret < 0) {
        shell_error(sh, "Failed to start scan: %d", ret);
        return ret;
    }

    return 0;
}

// BLE stop scan command
static int cmd_ble_stop_scan(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    if (!g_ble) {
        shell_error(sh, "BLE not initialized");
        return -ENODEV;
    }

    g_ble->stopScan();
    shell_print(sh, "Scan stopped");
    return 0;
}

// BLE connect command
static int cmd_ble_connect(const struct shell *sh, size_t argc, char **argv)
{
    if (!g_ble) {
        shell_error(sh, "BLE not initialized");
        return -ENODEV;
    }

    if (argc < 2) {
        shell_error(sh, "Usage: ble connect <addr>");
        shell_print(sh, "Example: ble connect AA:BB:CC:DD:EE:FF");
        return -EINVAL;
    }

    const char* addr = argv[1];
    shell_print(sh, "Connecting to %s...", addr);

    int ret = g_ble->connect(addr);
    if (ret < 0) {
        shell_error(sh, "Failed to connect: %d", ret);
        return ret;
    }

    shell_print(sh, "Connection initiated (check logs for status)");
    return 0;
}

// BLE disconnect command
static int cmd_ble_disconnect(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    if (!g_ble) {
        shell_error(sh, "BLE not initialized");
        return -ENODEV;
    }

    if (!g_ble->isConnected()) {
        shell_warn(sh, "Not connected to any device");
        return 0;
    }

    g_ble->disconnect();
    shell_print(sh, "Disconnected");
    return 0;
}

// BLE status command
static int cmd_ble_status(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    if (!g_ble) {
        shell_error(sh, "BLE not initialized");
        return -ENODEV;
    }

    shell_print(sh, "=== BLE Status ===");
    
    if (g_ble->isConnected()) {
        char addr[20];
        if (g_ble->getConnectedAddr(addr, sizeof(addr)) == 0) {
            shell_print(sh, "Status: Connected");
            shell_print(sh, "Device: %s", addr);
        } else {
            shell_print(sh, "Status: Connected (address unavailable)");
        }
    } else {
        shell_print(sh, "Status: Not connected");
    }

    return 0;
}

// Define RTP subcommands
SHELL_STATIC_SUBCMD_SET_CREATE(rtp_cmds,
    SHELL_CMD_ARG(start, NULL, 
                  "Connect to RTP server and start receiving\n"
                  "Usage: rtp start <server_ip> <port>\n"
                  "  server_ip - Server IP address (e.g., 192.168.86.100)\n"
                  "  port - Server UDP port (e.g., 5004)", 
                  cmd_rtp_start, 3, 0),
    SHELL_CMD_ARG(stop, NULL, 
                  "Stop RTP receiver", 
                  cmd_rtp_stop, 1, 0),
    SHELL_CMD_ARG(status, NULL, 
                  "Show RTP receiver status", 
                  cmd_rtp_status, 1, 0),
    SHELL_SUBCMD_SET_END
);

// Define BLE subcommands
SHELL_STATIC_SUBCMD_SET_CREATE(ble_cmds,
    SHELL_CMD_ARG(scan, NULL, 
                  "Scan for Bluetooth devices\n"
                  "Usage: ble scan [timeout_sec]\n"
                  "  timeout_sec - Scan duration (default: 10)", 
                  cmd_ble_scan, 1, 1),
    SHELL_CMD_ARG(stop, NULL, 
                  "Stop scanning", 
                  cmd_ble_stop_scan, 1, 0),
    SHELL_CMD_ARG(connect, NULL, 
                  "Connect to a Bluetooth device\n"
                  "Usage: ble connect <addr>\n"
                  "  addr - Device address (e.g., AA:BB:CC:DD:EE:FF)", 
                  cmd_ble_connect, 2, 0),
    SHELL_CMD_ARG(disconnect, NULL, 
                  "Disconnect from device", 
                  cmd_ble_disconnect, 1, 0),
    SHELL_CMD_ARG(status, NULL, 
                  "Show BLE status", 
                  cmd_ble_status, 1, 0),
    SHELL_SUBCMD_SET_END
);

// Register root commands
SHELL_CMD_REGISTER(rtp, &rtp_cmds, "RTP receiver commands", NULL);
SHELL_CMD_REGISTER(ble, &ble_cmds, "Bluetooth LE commands", NULL);
SHELL_CMD_REGISTER(status, NULL, "Show connection status", cmd_status);
SHELL_CMD_REGISTER(test, NULL, "Test print output", cmd_test_print);

void shell_init(RtpReceiver& rtp, BleAudio& ble)
{
    g_rtp = &rtp;
    g_ble = &ble;
    LOG_INF("Shell commands initialized");
}
