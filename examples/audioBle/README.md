# WiFi RTP Receiver for nRF7002-DK

A C++ application that receives RTP audio streams over WiFi with **interactive shell control**.

## Overview

Features:
- ✅ **Interactive Shell/CLI** - Manual WiFi connection and RTP control
- ✅ WiFi connection (WPA2) via command line or auto-connect
- ✅ UDP socket server with manual start/stop
- ✅ RTP packet reception and parsing
- ✅ **Bluetooth LE** - Scan and connect to BLE devices
- ✅ **Dual-core operation** - nRF5340 Application + Network cores
- ✅ Modern C++ practices (references, std::string, std::array)

**Current Status:** WiFi RTP reception + BLE connection working. Audio streaming over BLE in progress.

## Hardware Required

- **nRF7002-DK** (Nordic Semiconductor development kit with nRF5340 + nRF7002)
  - nRF5340: Dual-core Arm Cortex-M33 (Application + Network cores)
  - nRF7002: WiFi 6 companion IC
- WiFi network (2.4GHz)
- Mac/PC for streaming audio
- Optional: BLE-enabled device for testing Bluetooth features

## Architecture

```
┌─────────────┐        WiFi         ┌──────────────────────────┐
│   Mac/PC    │─────────────────────▶│     nRF7002-DK          │
│             │    RTP over UDP      │                          │
│ (Python     │       Port 5004      │  ┌────────────────────┐  │
│  Streamer)  │                      │  │ Application Core   │  │
└─────────────┘                      │  │ - WiFi (nRF7002)  │  │
                                     │  │ - BLE Host Stack   │  │
                                     │  │ - RTP Receiver     │  │
                                     │  │ - Shell/CLI        │  │
                                     │  └─────────┬──────────┘  │
                                     │            │ IPC         │
                                     │  ┌─────────▼──────────┐  │
                                     │  │ Network Core       │  │
                                     │  │ - BT Controller    │  │
                                     │  │ - HCI IPC          │  │
       Bluetooth LE                  │  └────────────────────┘  │
    ┌──────────────────────────────────────────┘                │
    │                                 └──────────────────────────┘
    ▼
┌─────────────┐
│ BLE Device  │
│ (e.g., Mac, │
│  Headphones)│
└─────────────┘
```

## Project Structure

```
audioBle/
├── CMakeLists.txt          # Build configuration (with sysbuild)
├── prj.conf                # Application core Zephyr config
├── Kconfig                 # Configuration menu
├── Kconfig.sysbuild        # Sysbuild configuration
├── sysbuild.conf           # Sysbuild settings (network core)
├── sysbuild/
│   └── hci_ipc/
│       └── prj.conf        # Network core configuration overlay
├── src/
│   ├── main.cpp            # Main application
│   ├── net/
│   │   ├── wifi_mgr.c      # WiFi connection management
│   │   ├── wifi_mgr.h
│   │   ├── rtp_receiver.cpp # RTP/UDP packet reception
│   │   └── rtp_receiver.hpp
│   ├── ble/
│   │   ├── ble_audio.cpp   # BLE scanning, connection
│   │   └── ble_audio.hpp
│   └── cli/
│       ├── shell_commands.cpp # CLI interface (WiFi, RTP, BLE)
│       └── shell_commands.hpp
└── tools/
    └── stream_audio.py     # Python audio streaming tool
```

## C++ Design Decisions

**Why pointers for output parameters?**
- Output parameters use pointers (e.g., `const uint8_t** payload`) - this is idiomatic for "out" params
- Input parameters use const references (e.g., `const std::string& ssid`) - cleaner than pointers

**Why C arrays instead of std::vector?**
- Fixed-size buffers use stack allocation (C arrays or `std::array<>`) 
- Avoids heap fragmentation in embedded systems
- `std::vector` would require dynamic allocation which is expensive for real-time audio

**Modern C++ where it helps:**
- `std::string` for dynamic text (worth the allocation for flexibility)
- `std::array<>` for fixed-size containers with bounds checking
- References instead of pointers for non-null parameters

## Building the Firmware

### Prerequisites

1. Install [nRF Connect SDK](https://www.nordicsemi.com/Products/Development-software/nrf-connect-sdk) (v2.9.2 or later)
2. Set up Zephyr environment
3. Install nRF Command Line Tools (includes `nrfjprog`)

### Important: Dual-Core Architecture

The nRF5340 has **two cores** that must be flashed separately:

- **Application Core (CPUAPP)**: Runs WiFi, BLE host, RTP receiver, and main application
- **Network Core (CPUNET)**: Runs Bluetooth controller (HCI IPC firmware)

Both cores are required for Bluetooth functionality!

### Configure WiFi Credentials (Optional)

For **auto-connect mode**, edit `prj.conf`:

```bash
west build -t menuconfig
```

Navigate to: `WiFi RTP Receiver Settings` and set:
- **WIFI_SSID**: Your WiFi network name
- **WIFI_PSK**: Your WiFi password
- **RTP_UDP_PORT**: UDP port (default: 5004)

**Note:** If you leave SSID as "MyNetwork", the device will wait for manual shell commands instead of auto-connecting.

### Build

The build system uses **sysbuild** to compile both cores automatically:

```bash
# From the audioBle directory
west build -b nrf7002dk/nrf5340/cpuapp
```

This generates:
- `build/merged.hex` - Application core firmware (WiFi + BLE host)
- `build/merged_CPUNET.hex` - Network core firmware (Bluetooth controller)

### Flash Both Cores

**You must flash BOTH cores** for Bluetooth to work:

#### 1. Flash Network Core (Bluetooth Controller)

```bash
nrfjprog --program build/merged_CPUNET.hex --chiperase --verify -f nrf53 --coprocessor CP_NETWORK --reset
```

Expected output:
```
[ #################### ]   0.3s | Erase file - Done erasing
[ #################### ]   1.0s | Program file - Done programming
[ #################### ]   1.0s | Verify file - Done verifying
Applying system reset.
Run.
```

#### 2. Flash Application Core (Main Firmware)

```bash
nrfjprog --program build/merged.hex --chiperase --verify -f nrf53 --coprocessor CP_APPLICATION --reset
```

Expected output:
```
[ #################### ]   0.5s | Erase file - Done erasing
[ #################### ]   6.0s | Program file - Done programming
[ #################### ]   6.1s | Verify file - Done verifying
Applying system reset.
Run.
```

**⚠️ Important Notes:**
- Always flash the **Network Core first**, then the Application Core
- Use `--chiperase` for the first flash or when making major changes
- For incremental updates (code-only changes), you can omit `--chiperase` and use `--sectorerase` or just `--program --verify` for faster flashing
- If you only changed application code (not Bluetooth configuration), you can skip reflashing the Network Core

### Quick Incremental Flash (Development)

After making changes to your application code:

```bash
# Rebuild
west build -b nrf7002dk/nrf5340/cpuapp

# Flash only application core (faster)
nrfjprog --program build/merged.hex --verify -f nrf53 --coprocessor CP_APPLICATION --reset
```

### Alternative: Use West Flash (Slower but Automatic)

```bash
west flash
```

This flashes both cores but is slower than using `nrfjprog` directly.

## Running the Demo

### Option 1: Interactive Shell Mode (Recommended)

### 1. Flash and Monitor the nRF7002-DK

```bash
west flash
west build -t monitor
```

You'll see the shell prompt:
```
*** Booting nRF Connect SDK v2.x.x ***
[00:00:00] <inf> main: === WiFi RTP Receiver ===
[00:00:00] <inf> main: Board: nRF7002-DK
[00:00:00] <inf> main: 
[00:00:00] <inf> main: Use shell commands to control:
[00:00:00] <inf> main:   wifi connect <ssid> <password>  - Connect to WiFi
[00:00:00] <inf> main:   wifi status                     - Show WiFi status
[00:00:00] <inf> main:   rtp start [port]                - Start RTP receiver
[00:00:00] <inf> main:   rtp status                      - Show RTP status
[00:00:00] <inf> main: 
[00:00:00] <inf> main: Ready! Type 'help' for available commands

wifi-rtp:~$ 
```

### 2. Connect to WiFi via Shell

```bash
wifi-rtp:~$ wifi connect MyHomeNetwork MyPassword123
```

Output:
```
Connecting to WiFi: MyHomeNetwork
WiFi connected!
IP Address: 192.168.1.100
```

### 3. Start RTP Receiver

```bash
wifi-rtp:~$ rtp start
```

Output:
```
Starting RTP receiver on port 5004...
RTP receiver started!
Listening on: 192.168.1.100:5004

Stream audio with:
  python3 stream_audio.py song.mp3 192.168.1.100 5004
```

### 4. (Optional) Test Bluetooth LE

Scan for nearby BLE devices:

```bash
wifi-rtp:~$ ble scan 10
Starting BLE scan for 10 seconds...
[00:00:04] <inf> ble_audio: Found: AirPods Pro [00:F3:9F:76:20:F4 (public)] RSSI: -50 dBm
[00:00:05] <inf> ble_audio: Found: <Unknown> [5E:CF:E9:6E:FE:0E (random)] RSSI: -43 dBm
...
```

Connect to a device:

```bash
wifi-rtp:~$ ble connect 00:F3:9F:76:20:F4
Connecting to 00:F3:9F:76:20:F4...
Connection initiated (check logs for status)

wifi-rtp:~$ ble status
=== BLE Status ===
Status: Connected (address unavailable)
```

**Note:** Audio streaming over BLE is not yet implemented. Currently supports scanning and connecting only.

### 5. Stream Audio from Your Mac

See instructions below in "Streaming Audio" section.

### 6. Check Status Anytime

```bash
wifi-rtp:~$ wifi status
WiFi Status: Connected
IP Address: 192.168.1.100

wifi-rtp:~$ rtp status
RTP Receiver: Running
Port: 5004
Address: 192.168.1.100:5004
```

See [SHELL_COMMANDS.md](SHELL_COMMANDS.md) for complete command reference.

---

### Option 2: Auto-Connect Mode

If you configure WiFi credentials in `prj.conf` (change from "MyNetwork"), the device will automatically:
1. Connect to WiFi on boot
2. Start RTP receiver on the configured port

### 1. Flash and Monitor

```bash
west flash
# In another terminal:
west build -t monitor
```

You should see output like:
```
*** Booting nRF Connect SDK v2.x.x ***
[00:00:00] <inf> main: === WiFi RTP Receiver ===
[00:00:00] <inf> main: Auto-connecting to configured WiFi...
[00:00:03] <inf> wifi_manager: WiFi connected successfully
[00:00:05] <inf> wifi_manager: IPv4 address obtained: 192.168.1.100
[00:00:05] <inf> main: WiFi connected: 192.168.1.100
[00:00:05] <inf> main: Starting RTP receiver on port 5004...
[00:00:05] <inf> rtp_receiver: RTP receiver started on port 5004
[00:00:05] <inf> main: RTP receiver started!
[00:00:05] <inf> main: Send audio to: 192.168.1.100:5004
```

**Note the IP address!** You'll need it for streaming.

## Streaming Audio from Mac/PC

### 2. Stream Audio from Your Mac

Install Python dependencies:
```bash
pip3 install pydub
```

Stream an audio file:
```bash
cd tools/
python3 stream_audio.py /path/to/your/song.mp3 192.168.1.100 5004
```

Replace `192.168.1.100` with your nRF7002-DK's IP address (from `wifi status` or boot logs).

### 3. Verify Reception

On the nRF7002-DK console, you should see:
```
[00:01:23] <inf> rtp_receiver: RTP receiver thread started
[00:01:25] <inf> rtp_receiver: Received RTP from 192.168.1.50:54321 - 960 bytes payload
[00:01:25] <dbg> rtp_receiver: RTP: seq=1, ts=0, pt=11, payload=960 bytes
[00:01:25] <inf> rtp_receiver: Received RTP from 192.168.1.50:54321 - 960 bytes payload
...
```

## Configuration Options

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_WIFI_SSID` | "MyNetwork" | WiFi network name |
| `CONFIG_WIFI_PSK` | "MyPassword" | WiFi password |
| `CONFIG_RTP_UDP_PORT` | 5004 | UDP port for RTP |

## Technical Details

### RTP Format
- **Payload Type**: 11 (L16 - Linear PCM 16-bit)
- **Sample Rate**: 48000 Hz
- **Channels**: Mono
- **Packet Size**: ~20ms of audio (960 bytes @ 48kHz)

### WiFi
- **Frequency**: 2.4 GHz
- **Security**: WPA2-PSK
- **DHCP**: Enabled

## Troubleshooting

### WiFi won't connect
- Verify SSID and password in `prj.conf`
- Ensure you're using 2.4GHz (5GHz not supported)
- Check signal strength

### No RTP packets received
- Verify IP address matches
- Check firewall on your Mac
- Ensure both devices are on same network
- Try: `ping <nrf_ip_address>`

### Build errors
- Ensure nRF Connect SDK is properly installed
- Check Zephyr version compatibility
- Try: `west update`

## Next Steps

Current status and roadmap:

### ✅ Completed
1. WiFi connectivity with WPA2-PSK
2. RTP/UDP packet reception
3. Interactive shell/CLI interface
4. Dual-core nRF5340 operation (Application + Network cores)
5. Bluetooth LE scanning and connection
6. BLE device discovery and pairing

### 🔄 In Progress
- BLE audio streaming implementation
- Audio codec selection (L2CAP CoC vs LE Audio)

### 🔲 Future Enhancements
1. Audio buffering and processing
2. LC3 codec integration for LE Audio
3. Complete BLE audio transmission
4. Connection to LE Audio headphones or custom receiver app

### Notes on BLE Audio

**Current limitation:** Most consumer headphones (AirPods, Beats, etc.) use **Bluetooth Classic A2DP** for audio, not BLE. The current firmware uses HCI IPC which only supports **Bluetooth Low Energy (BLE)**.

**Options for audio streaming:**
- **LE Audio devices** - Newer headphones with LC3 codec support (e.g., Samsung Galaxy Buds2 Pro, Google Pixel Buds Pro)
- **Custom receiver** - Create a macOS/iOS/Android app to receive audio over BLE L2CAP or GATT
- **Bluetooth Classic** - Switch to different network core firmware supporting both BLE + Classic (complex)

## License

This project is for educational/development purposes.

## Resources

- [nRF Connect SDK Documentation](https://developer.nordicsemi.com/nRF_Connect_SDK/doc/latest/nrf/index.html)
- [nRF7002-DK Product Page](https://www.nordicsemi.com/Products/Development-hardware/nRF7002-DK)
- [RTP RFC 3550](https://tools.ietf.org/html/rfc3550)
