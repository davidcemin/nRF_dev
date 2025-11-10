#pragma once

#include "../net/rtp_receiver.hpp"
#include "../ble/ble_audio.hpp"

/**
 * @brief Initialize shell commands for WiFi, RTP, and BLE control
 * @param rtp Reference to RtpReceiver instance
 * @param ble Reference to BleAudio instance
 */
void shell_init(RtpReceiver& rtp, BleAudio& ble);
