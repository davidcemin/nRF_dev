#pragma once

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <cstdint>
#include <cstddef>

/**
 * @brief BLE Audio Manager - Handles Bluetooth LE audio connections
 * 
 * This class manages BLE scanning, connection, and audio streaming to
 * Bluetooth headphones or speakers. Initially uses basic GATT/L2CAP,
 * with future support for LE Audio (LC3 codec).
 */
class BleAudio {
public:
    BleAudio() = default;
    ~BleAudio();

    /**
     * @brief Initialize Bluetooth subsystem
     * @return 0 on success, negative error code on failure
     */
    int init();

    /**
     * @brief Start scanning for Bluetooth devices
     * @param timeout_sec Scan duration in seconds (0 = scan until stopped)
     * @return 0 on success, negative error code on failure
     */
    int startScan(uint32_t timeout_sec = 10);

    /**
     * @brief Stop scanning
     */
    void stopScan();

    /**
     * @brief Connect to a Bluetooth device by address
     * @param addr Bluetooth device address (e.g., "AA:BB:CC:DD:EE:FF")
     * @return 0 on success, negative error code on failure
     */
    int connect(const char* addr);

    /**
     * @brief Disconnect from current device
     */
    void disconnect();

    /**
     * @brief Check if connected to a device
     */
    bool isConnected() const { return m_conn != nullptr; }

    /**
     * @brief Send audio data over Bluetooth
     * @param data Audio data buffer
     * @param length Data length in bytes
     * @return Number of bytes sent, or negative error code
     * 
     * Note: Currently a placeholder. Will implement L2CAP or LE Audio streaming.
     */
    int sendAudio(const uint8_t* data, size_t length);

    /**
     * @brief Get connected device address
     * @param addr Buffer to store address string (min 18 bytes)
     * @return 0 on success, negative if not connected
     */
    int getConnectedAddr(char* addr, size_t len) const;

    /**
     * @brief Scan callback (called for each discovered device)
     */
    static void scanCallback(const bt_addr_le_t *addr, int8_t rssi,
                             uint8_t type, struct net_buf_simple *ad);

    /**
     * @brief Connection callback (called when connected/disconnected)
     */
    static void connectionCallback(struct bt_conn *conn, uint8_t err);
    static void disconnectionCallback(struct bt_conn *conn, uint8_t reason);

private:
    struct bt_conn* m_conn = nullptr;
    bool m_initialized = false;
    bool m_scanning = false;
};
