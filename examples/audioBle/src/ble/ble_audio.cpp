#include "ble_audio.hpp"
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>
#include <cstring>

LOG_MODULE_REGISTER(ble_audio, LOG_LEVEL_INF);

// Static instance pointer for callbacks
static BleAudio* g_ble_instance = nullptr;

// Connection callbacks structure
static struct bt_conn_cb conn_callbacks = {
    .connected = BleAudio::connectionCallback,
    .disconnected = BleAudio::disconnectionCallback,
};

BleAudio::~BleAudio()
{
    disconnect();
}

int BleAudio::init()
{
    if (m_initialized) {
        LOG_WRN("BLE already initialized");
        return 0;
    }

    LOG_INF("Initializing Bluetooth...");

    int err = bt_enable(NULL);
    if (err) {
        LOG_ERR("Bluetooth init failed (err %d)", err);
        return err;
    }

    LOG_INF("Bluetooth initialized successfully");

    // Register connection callbacks
    bt_conn_cb_register(&conn_callbacks);

    // Store instance for callbacks
    g_ble_instance = this;

    m_initialized = true;
    return 0;
}

void BleAudio::scanCallback(const bt_addr_le_t *addr, int8_t rssi,
                             uint8_t type, struct net_buf_simple *ad)
{
    char addr_str[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(addr, addr_str, sizeof(addr_str));

    // Parse advertisement data for device name and services
    char name[30] = {0};
    bool has_audio_service = false;
    uint8_t *data_ptr = ad->data;
    uint8_t data_len = ad->len;

    while (data_len > 1) {
        uint8_t field_len = data_ptr[0];
        uint8_t field_type = data_ptr[1];

        if (field_len == 0 || field_len >= data_len) {
            break;
        }

        // Check for complete or shortened local name
        if (field_type == BT_DATA_NAME_COMPLETE || field_type == BT_DATA_NAME_SHORTENED) {
            size_t name_len = field_len - 1;
            if (name_len > sizeof(name) - 1) {
                name_len = sizeof(name) - 1;
            }
            memcpy(name, &data_ptr[2], name_len);
            name[name_len] = '\0';
        }
        // Check for audio-related service UUIDs (A2DP Sink: 0x110B, Headset: 0x1108, etc.)
        else if (field_type == BT_DATA_UUID16_SOME || field_type == BT_DATA_UUID16_ALL) {
            for (size_t i = 2; i < field_len + 1; i += 2) {
                if (i + 1 < field_len + 1) {
                    uint16_t uuid = data_ptr[i] | (data_ptr[i + 1] << 8);
                    // Common audio service UUIDs
                    if (uuid == 0x110B || uuid == 0x110A || uuid == 0x1108 || 
                        uuid == 0x111E || uuid == 0x110D) {
                        has_audio_service = true;
                    }
                }
            }
        }

        data_ptr += field_len + 1;
        data_len -= field_len + 1;
    }

    if (name[0] != '\0') {
        const char* type_hint = has_audio_service ? " [AUDIO]" : "";
        LOG_INF("Found: %s%s [%s] RSSI: %d dBm", name, type_hint, addr_str, rssi);
    } else {
        const char* type_hint = has_audio_service ? " [AUDIO]" : "";
        LOG_INF("Found: <Unknown>%s [%s] RSSI: %d dBm", type_hint, addr_str, rssi);
    }
}

int BleAudio::startScan(uint32_t timeout_sec)
{
    if (!m_initialized) {
        LOG_ERR("BLE not initialized");
        return -EINVAL;
    }

    if (m_scanning) {
        LOG_WRN("Already scanning");
        return -EALREADY;
    }

    LOG_INF("Starting BLE scan%s...", timeout_sec ? "" : " (continuous)");

    struct bt_le_scan_param scan_param = {
        .type       = BT_LE_SCAN_TYPE_ACTIVE,
        .options    = BT_LE_SCAN_OPT_NONE,
        .interval   = BT_GAP_SCAN_FAST_INTERVAL,
        .window     = BT_GAP_SCAN_FAST_WINDOW,
    };

    int err = bt_le_scan_start(&scan_param, scanCallback);
    if (err) {
        LOG_ERR("Scan start failed (err %d)", err);
        return err;
    }

    m_scanning = true;

    // TODO: Implement timeout mechanism if timeout_sec > 0

    LOG_INF("Scan started. Look for devices in the log output.");
    LOG_INF("Use 'ble connect <addr>' to connect to a device.");
    
    return 0;
}

void BleAudio::stopScan()
{
    if (!m_scanning) {
        return;
    }

    int err = bt_le_scan_stop();
    if (err) {
        LOG_ERR("Scan stop failed (err %d)", err);
    } else {
        LOG_INF("Scan stopped");
    }

    m_scanning = false;
}

void BleAudio::connectionCallback(struct bt_conn *conn, uint8_t err)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    if (err) {
        LOG_ERR("Failed to connect to %s (err %u)", addr, err);
        if (g_ble_instance) {
            g_ble_instance->m_conn = nullptr;
        }
        return;
    }

    LOG_INF("Connected: %s", addr);

    if (g_ble_instance) {
        // Take a reference to the connection
        g_ble_instance->m_conn = bt_conn_ref(conn);
    }
}

void BleAudio::disconnectionCallback(struct bt_conn *conn, uint8_t reason)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    LOG_INF("Disconnected: %s (reason %u)", addr, reason);

    if (g_ble_instance && g_ble_instance->m_conn == conn) {
        bt_conn_unref(g_ble_instance->m_conn);
        g_ble_instance->m_conn = nullptr;
    }
}

int BleAudio::connect(const char* addr_str)
{
    if (!m_initialized) {
        LOG_ERR("BLE not initialized");
        return -EINVAL;
    }

    if (m_conn) {
        LOG_WRN("Already connected");
        return -EALREADY;
    }

    // Stop scanning if active
    if (m_scanning) {
        stopScan();
    }

    // Parse address string - try public first (common for AirPods, headphones)
    bt_addr_le_t addr;
    int err = bt_addr_le_from_str(addr_str, "public", &addr);
    if (err) {
        // Try random address
        err = bt_addr_le_from_str(addr_str, "random", &addr);
        if (err) {
            LOG_ERR("Invalid address format: %s", addr_str);
            return -EINVAL;
        }
    }

    // Check if there's an existing connection object for this address
    struct bt_conn *existing = bt_conn_lookup_addr_le(BT_ID_DEFAULT, &addr);
    if (existing) {
        LOG_WRN("Found existing connection object, unreferencing it");
        bt_conn_unref(existing);
    }

    LOG_INF("Connecting to %s...", addr_str);

    // Create static connection and create parameters (can't use temporary array macros)
    static struct bt_le_conn_param conn_param = BT_LE_CONN_PARAM_INIT(
        BT_GAP_INIT_CONN_INT_MIN,
        BT_GAP_INIT_CONN_INT_MAX,
        0,
        400
    );
    
    static struct bt_conn_le_create_param create_param = BT_CONN_LE_CREATE_PARAM_INIT(
        BT_CONN_LE_OPT_NONE,
        BT_GAP_SCAN_FAST_INTERVAL,
        BT_GAP_SCAN_FAST_WINDOW
    );

    err = bt_conn_le_create(&addr, &create_param, &conn_param, &m_conn);
    if (err) {
        LOG_ERR("Create connection failed (err %d)", err);
        m_conn = nullptr;
        return err;
    }

    LOG_INF("Connection initiated...");
    return 0;
}

void BleAudio::disconnect()
{
    if (!m_conn) {
        return;
    }

    LOG_INF("Disconnecting...");

    int err = bt_conn_disconnect(m_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    if (err) {
        LOG_ERR("Disconnect failed (err %d)", err);
    }

    bt_conn_unref(m_conn);
    m_conn = nullptr;
}

int BleAudio::sendAudio(const uint8_t* data, size_t length)
{
    if (!m_conn) {
        LOG_WRN("Not connected - cannot send audio");
        return -ENOTCONN;
    }

    // TODO: Implement actual audio streaming
    // For LE Audio: Use ISO channels (bt_iso_chan_send)
    // For classic BLE: Would need to implement L2CAP CoC or custom GATT characteristics
    
    LOG_DBG("sendAudio called with %zu bytes (not yet implemented)", length);
    
    return 0;  // Placeholder
}

int BleAudio::getConnectedAddr(char* addr, size_t len) const
{
    if (!m_conn || len < BT_ADDR_LE_STR_LEN) {
        return -EINVAL;
    }

    bt_addr_le_to_str(bt_conn_get_dst(m_conn), addr, len);
    return 0;
}
