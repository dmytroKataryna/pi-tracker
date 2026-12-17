# pi-tracker

[![CI](https://github.com/dmytroKataryna/pi-tracker/actions/workflows/ci.yml/badge.svg)](https://github.com/dmytroKataryna/pi-tracker/actions/workflows/ci.yml)

Embedded Linux project on a Raspberry Pi 5 in modern C++ (C++20): a small drone companion-computer
stack. Userspace sensor drivers, a multithreaded sensor daemon with UDP telemetry, camera capture with
H.264/RTP streaming, marker and object detection (OpenCV, Hailo-8L NPU), MAVLink and MSP
flight-controller protocols, a Qt ground station, unit tests and CI.

## Highlights

Measured on the Pi with the programs in this repository:

| Part | What it does | Result |
|---|---|---|
| [Sensors](#imu-driver-mpu-6500) | MPU-6500 IMU over I2C, TF-Luna lidar over UART, userspace drivers | 100 Hz each |
| [sensord](#sensord) | sensor threads → queue → UDP telemetry; systemd service with watchdogs | `imu 100/s, lidar 100/s, send errors 0` |
| [Camera](#camera-capture) | libcamera capture, 1280×720 YUV420 | 30.0 fps, interval jitter 0.002 ms, 0 lost |
| [Video](#h264-streaming) | camera → GStreamer appsrc → x264 → RTP over UDP | 30 fps at 2 Mbit/s, sensor → encoded ≈17 ms |
| [Markers](#aruco-markers-and-a-follow-command) | ArUco detection (OpenCV) and a P-controller follow command | detection 7.6 ms, sensor → result 20 ms |
| [NPU](#object-detection-on-the-hailo-8l-npu) | YOLOv8s on the Hailo-8L through HailoRT | 30 fps, NPU ≈17 ms, sensor → result ≈32 ms |
| [MAVLink](#mavlink-and-ardupilot-sitl) | own MAVLink 2 parser, telemetry from ArduPilot SITL | HEARTBEAT, ATTITUDE, GLOBAL_POSITION_INT, SYS_STATUS |
| [MSP](#msp-to-a-betaflight-flight-controller) | MSP v1 client for a real Betaflight flight controller | attitude 10 times a second over USB |
| [GCS](#ground-control-station-qt) | Qt 6 / QML ground station with an artificial horizon | MAVLink over UDP 14550 |
| [Tests and CI](#tests-and-ci) | GoogleTest; GitHub Actions on x86-64, arm64 and macOS, plus ASan/UBSan | 100 tests |

## Hardware

![Bench setup: camera, flight controller, lidar, Raspberry Pi 5 with the AI HAT+, sensor boards and a logic analyzer](docs/images/hardware.jpg)

*Top row, left to right: the IMX708 camera on a stand, the SpeedyBee F405 V4 flight controller, the
TF-Luna lidar wired to the Pi, the Raspberry Pi 5 with the AI HAT+ (Hailo-8L). Bottom: the GY-302 and
GY-521 sensor boards, the logic analyzer and the Raspberry Pi Debug Probe.*

| Part | Notes |
|---|---|
| Raspberry Pi 5 | Debian 13 (trixie), kernel 6.18 |
| GY-521 IMU board | sold as MPU-6050, but `WHO_AM_I = 0x70` shows it is an **MPU-6500** (I2C `0x68`) |
| GY-302 (BH1750) | ambient light sensor (I2C `0x23`) |
| Benewake TF-Luna | ToF lidar, 0.2–8 m, UART 115200 8N1, 100 frames/s |
| Camera with a Sony IMX708 sensor | CSI, captured through libcamera |
| Raspberry Pi AI HAT+ | Hailo-8L NPU (13 TOPS) on PCIe, HailoRT 4.23 |
| SpeedyBee F405 V4 | flight controller with Betaflight 4.5.1, read over MSP via USB |
| Logic analyzer | 24 MHz, 8 channels (FX2-based, works with sigrok via `fx2lafw`) |
| Raspberry Pi Debug Probe | USB to UART and SWD adapter; serial console through the Pi 5's 3-pin debug UART connector |

## Project layout

```
include/pi_tracker/   public headers of the pitracker libraries
  fd.h, unique_fd.h     RAII owners of a Linux file descriptor (move-only)
  ring_buffer.h         fixed-capacity ring buffer, no heap allocation
  thread_safe_queue.h   blocking queue (mutex + condition_variable): popFor timeout, optional capacity
  blocking_queue.h      bounded blocking queue
  drop_oldest_queue.h   non-blocking push that drops the oldest item: the newest data wins
  i2c_device.h          register-level I2C access via I2C_RDWR (repeated START)
  imu.h                 MPU-6500 driver: init, ranges, DLPF, gyro calibration
  serial_port.h         UART in raw mode (termios), read with 100 ms timeout; Linux and macOS
  tf_luna.h             byte-stream parser for TF-Luna frames (sync + checksum)
  udp_sender.h          UDP datagram sender (IPv4)
  camera_capture.h      libcamera capture: YUV420 stream, buffers, a callback per frame
  mapped_buffer.h       RAII read-only mmap of a camera dmabuf
  yuv420.h              non-owning view of an I420 frame
  h264_streamer.h       camera frames → GStreamer → H.264 over RTP/UDP, latency statistics
  h264_nal.h            splits an H.264 Annex B stream into NAL units
  marker_detector.h     ArUco detection on the Y plane (OpenCV), zero-copy cv::Mat wrapper
  follow.h              distance estimate and P-controller follow command
  hailo_detector.h      YOLO on the Hailo NPU: HailoRT Expected → exceptions, NMS output parsing
  mavlink.h             MAVLink 2 frame parser (CRC with CRC_EXTRA) and telemetry messages
  msp.h                 MSP v1 request encoder and state-machine parser
  ubx.h                 u-blox UBX frames (Fletcher-8 checksum) and a byte-by-byte parser
  length_framing.h      length-prefixed messages over a byte stream
  tcp_io.h              sendAll / receiveSome over TCP
  latency_stats.h       latency percentiles over a sliding window
src/                  library sources
apps/sensord.cpp      sensor daemon: IMU + lidar threads → queue → UDP
deploy/               systemd unit and its configuration file
gcs/                  Qt 6 ground control station (separate CMake project, builds on the Mac)
portable/             CMake project for the hardware-independent code and the unit tests
tests/                GoogleTest unit tests
sandbox/              exercises and experiments, each built as its own executable
data/                 recorded sensor logs and logic analyzer captures
docs/                 study notes and interview Q&A (in Ukrainian)
.github/workflows/    CI
```

## Build

The main project builds on the Pi; it needs libcamera, GStreamer, OpenCV and HailoRT:

```bash
cmake -S . -B build
cmake --build build
```

`sudo cmake --install build` installs `sensord` to `/usr/local/bin` (see [sensord](#sensord)).

The hardware-independent code (protocols, parsers, serial port, queues) and the unit tests build
anywhere, including macOS:

```bash
cmake -S portable -B build-portable
cmake --build build-portable --parallel
ctest --test-dir build-portable --output-on-failure
```

The ground station needs Qt 6 (on the Mac: `brew install qtbase qtdeclarative`):

```bash
cmake -S gcs -B gcs/build
cmake --build gcs/build --parallel
./gcs/build/gcs_window
```

## IMU driver (MPU-6500)

- Initialisation follows the register map: reset, PLL clock, `WHO_AM_I` check,
  ±4 g / ±500 °/s ranges, on-chip low-pass filters (gyro ≈41 Hz, accel ≈45 Hz) against
  motor-vibration aliasing, 100 Hz sample rate.
- One 14-byte burst read per sample (accel, temperature, gyro) gives a consistent snapshot.
- Gyro bias is calibrated at startup by averaging 200 samples at rest.

`sandbox/day10_imu_logger.cpp` logs 10 s at 100 Hz (`sleep_until` scheduling) to CSV:

| Metric | Result |
|---|---|
| Samples / gaps | 1000 / 0 |
| I2C read time | ≈1.6 ms per sample (bus at 100 kHz) |
| Gyro at rest, max \|ω\| | ≈5 °/s before calibration → 0.15 °/s after |
| Integrated yaw drift over 10 s | −0.02° |

## Logic analyzer: I2C on the wire

Captured on the Pi with `sigrok-cli`, viewed in PulseView. Reading the `WHO_AM_I`
register of the IMU:

![I2C read of WHO_AM_I decoded in PulseView](data/logic_analyzer.png)

- `Address read: 68` — the address byte on the wire is `0xD1` (`0x68 << 1 | R`);
- `ACK` from the sensor, then `Data read: 70` — the MPU-6500 chip ID;
- `NACK` from the Pi (master: "no more bytes"), then `STOP`.

What the capture confirmed:

- **Bus time dominates the read.** A 14-byte register read is 153 SCL clocks
  (3 address/register bytes + 14 data bytes, 9 clocks each) ≈ 1.53 ms at 100 kHz, which
  matches the ≈1.6 ms measured in the logger. Raising the bus to 400 kHz should make it ~4× faster.
- **Trigger pitfall.** Triggering on the first falling edge of SDA without pre-trigger samples
  cut off the initial START, so the decoder skipped the register-address write and labelled
  the repeated START as a plain `S`. Capturing with a wider window (or pre-trigger) shows the
  full write → repeated START → read sequence.

Raw captures: `data/day11_whoami.sr`, `data/day11_logger.sr` (open in PulseView).

## Lidar (TF-Luna)

### Wiring

UART0 is enabled with `dtparam=uart0=on` in `/boot/firmware/config.txt` and appears as
`/dev/ttyAMA0` (`ttyAMA10` is the Pi 5 debug console). Signal lines are 3.3 V, so the
lidar connects directly; only its power pin takes 5 V. Wire with the Pi powered off.

| TF-Luna pin | Function | Raspberry Pi 5 header |
|---|---|---|
| 1 | +5V | pin 2 or 4 (5 V) |
| 2 | RXD/SDA | pin 8 — GPIO14, TXD0 (TX ↔ RX are crossed) |
| 3 | TXD/SCL | pin 10 — GPIO15, RXD0 |
| 4 | GND | pin 6 (GND) |
| 5 | Configuration input | not connected → UART mode (tied to GND it selects I2C mode) |
| 6 | Multiplexing output | not connected |

### Frame format

The lidar streams 9-byte frames at 100 Hz:

| Byte | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| Content | `0x59` | `0x59` | Dist_L | Dist_H | Amp_L | Amp_H | Temp_L | Temp_H | Checksum |

- **Header** `0x59 0x59` marks the start of a frame.
- **Distance** in cm, **little-endian** (low byte first) — the opposite of the big-endian
  MPU-6500 registers.
- **Amplitude** is the signal strength; below 100 or equal to 65535 (overexposure) the
  distance is unreliable.
- **Temperature** of the chip: `°C = raw / 8 − 256`.
- **Checksum** is the low byte of the sum of bytes 0–7.

At 115200 baud one bit lasts 8.68 µs, and a 9-byte frame (10 bits per byte with start and
stop bits) takes ≈0.78 ms on the wire.

### Implementation

- **`SerialPort`** opens the port in raw mode (`cfmakeraw`): no line buffering, no echo, no
  CR/LF translation and no control characters, which would corrupt a binary protocol.
  115200 8N1, no flow control. `VMIN = 0`, `VTIME = 1`: `read()` returns whatever arrived
  within 100 ms, possibly 0 bytes, so a silent sensor is detected instead of blocking forever.
- **`TfLunaParser::feed(byte)`** is a state machine. UART is a byte stream without
  boundaries: a `read()` may return half a frame or start in the middle of one. The parser hunts
  for `0x59 0x59`, collects 9 bytes, verifies the checksum and re-synchronises on a mismatch.
  Frames are decoded byte by byte with shifts, not by casting the buffer to a struct
  (padding and endianness would break that).
- **`sandbox/day12_parser_test.cpp`** checks the parser without hardware: leading garbage, a
  valid frame, a frame with a broken checksum and another valid frame give
  `frames: 2, checksum errors: 1`.

## sensord

A daemon that reads both sensors in their own threads and streams the data as UDP telemetry.

```
 ┌──────────────┐ push ┌───────────────────┐ popFor(100 ms) ┌──────────────────────┐  UDP  ┌────────────┐
 │ sd-imu       │─────►│                   │───────────────►│ main thread          │──────►│ ground PC  │
 │ 100 Hz, I2C  │      │  ThreadSafeQueue  │                │ std::visit → CSV line│       │ port 5005  │
 ├──────────────┤ push │  <SensorMessage>  │                │ watchdogs, stats     │       └────────────┘
 │ sd-lidar     │─────►│                   │                └──────────┬───────────┘
 │ 100 Hz, UART │      └───────────────────┘                           │ stderr
 └──────────────┘                                                      ▼
                                                                    journald
```

### Design

- **One owner per object.** `Imu` is used only by `sd-imu`, `SerialPort` only by `sd-lidar`,
  `UdpSender` only by the main thread. The queue is the only shared object, so the drivers need
  no locks.
- **Typed messages.** The queue holds `std::variant<ImuReading, LidarReading, SensorError>`;
  the main thread handles it with `std::visit` and an `Overloaded` set of lambdas, and a missing
  case is a compile error.
- **Errors cross threads as data.** An exception cannot leave a thread (it would call
  `std::terminate`), so each sensor thread catches it and pushes a `SensorError` message.
- **Fail fast at startup.** The UDP address is validated before touching the hardware. A fatal
  error (bad address, sensor not found) propagates out of `run()`, `main` logs it and returns
  exit code 1, so systemd restarts the service and the log shows a clear message.
- **Watchdogs.** Each sensor has a watchdog (IMU 100 ms, lidar 500 ms) driven by the data
  timestamps. It logs only state changes (`[watchdog] lidar: LOST` / `restored`), and it also
  fires when the consumer falls behind and the data in the queue gets stale.
- **Graceful shutdown.** `SIGINT`/`SIGTERM` set a lock-free `std::atomic<bool>`; the main loop
  wakes at least every 100 ms (`popFor`) and exits. The threads are declared last, so they are
  destroyed first: `std::jthread` requests stop and joins. Joining is bounded because the UART
  read times out after 100 ms. RAII then closes the serial port and the I2C device.
- **Diagnostics go to stderr**, which is unbuffered, so lines reach the journal immediately.
  Telemetry goes over UDP.

### Telemetry format

One UDP datagram per reading, a CSV line; `t_ms` is milliseconds since sensord started
(`steady_clock`):

```
imu,<t_ms>,<ax>,<ay>,<az>,<gx>,<gy>,<gz>      accel in m/s², gyro in °/s
lidar,<t_ms>,<distance_cm>,<amplitude>
```

```
imu,4461,-0.405,-0.005,-9.471,-0.06,-0.02,0.01
lidar,4470,130,1760
```

Once per second sensord logs its statistics; a typical run on the Pi:

```
imu 100/s, lidar 100/s, send errors 0, queue max 0
```

### Running

Manually (stop the service first, or two processes will fight over the sensors):

```bash
./build/sensord 192.168.0.172 5005     # host and port of the receiver; default 127.0.0.1:5005
```

As a systemd service — starts at boot and restarts after a crash:

```bash
sudo cmake --install build
sudo install -m 644 deploy/sensord.service /etc/systemd/system/sensord.service
sudo install -m 644 deploy/sensord.default /etc/default/sensord   # set SENSORD_HOST / SENSORD_PORT
sudo systemctl daemon-reload
sudo systemctl enable --now sensord
journalctl -u sensord -f
```

After a code change: `cmake --build build && sudo cmake --install build && sudo systemctl restart sensord`.
Raspberry Pi OS keeps the journal in RAM by default, so logs do not survive a reboot.

### Receiving

```bash
python3 -u -c '
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", 5005))
while True:
    print(s.recv(2048).decode(), end="")
'
```

`nc -u -l 5005` also works, but only until sensord restarts: netcat locks onto the first
sender's address and port, and a restarted sensord sends from a new source port.

## Camera capture

`CameraCapture` wraps libcamera: one 1280×720 YUV420 stream (sYCC, full range), 4 buffers, the image
rotated 180° in the camera pipeline.

- **The callback runs on libcamera's thread**, and `Frame::data` is a view into a camera buffer that
  goes back to the camera as soon as the callback returns. A consumer copies what it needs (for
  example the Y plane) and hands it to its own thread through a queue.
- **The callback must not block.** While it runs, the buffer is not returned and no new request is
  queued, so slow work there lowers the frame rate of the whole camera. Heavy processing runs on a
  worker thread.
- **Buffers are dmabufs**, mapped read-only by the RAII `MappedBuffer` (`mmap` / `munmap`).
- **Dropped frames** are detected from the `SensorTimestamp` intervals. The sequence number counts
  only delivered frames, so it shows no gap when the camera drops one.

`sandbox/day16_capture.cpp` measures the stream once per second (`latency` is from the sensor
timestamp to the callback):

```
30.0 fps | interval 33.32 ms (min 33.31, max 33.32, jitter 0.002) | lost 0 (seq gaps 0) | latency 11.3 ms | exp 19302 us, gain 1.5 | mean_y 111.6
```

## H.264 streaming

`H264Streamer` sends the camera frames as H.264 over RTP/UDP:

```
CameraCapture → appsrc → x264enc (ultrafast, zerolatency, 2 Mbit/s) → rtph264pay → udpsink
```

- **The camera thread only copies.** It copies the frame into a `GstBuffer` and pushes it to `appsrc`
  without waiting; the encoder runs on GStreamer's threads.
- **Latency cannot pile up.** `appsrc` holds at most 2 frames and drops the oldest
  (`leaky-type=downstream`), so a slow encoder or network loses frames instead of adding delay.
- **Latency is measured** by a pad probe on the encoder output. x264enc shifts timestamps by 1000
  hours, so they are converted through the pad's segment (`gst_segment_to_running_time`).
- **Ownership:** GStreamer objects and buffers live in `unique_ptr` with custom deleters
  (`gst_object_unref`, `gst_buffer_unref`); pipeline errors are read from the bus.
- **Intra refresh** (`intraRefresh`) replaces periodic IDR frames with a refresh band that sweeps the
  picture. With IDR frames the largest frame was 45–68 KB against an 8 KB average, 0.2–0.3 s of a
  2 Mbit/s radio link each time.

Statistics from `sandbox/day18_stream.cpp`, once per second:

```
30 in -> 30 out | 2001 kbit/s | frame avg   8.1 KB, max  46.0 KB | sensor->encoded avg 16.3 ms, max 17.7 ms
```

Receiving on another machine (the picture is already rotated on the Pi):

```bash
gst-launch-1.0 udpsrc port=5600 caps="application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96" \
  ! rtph264depay ! h264parse ! avdec_h264 ! videoconvert ! autovideosink sync=false
```

`h264_nal.h` splits an Annex B stream into NAL units; `sandbox/day17_nal.cpp` uses it to inspect
recorded streams (SPS/PPS, IDR and P slices, slices per frame, SEI).

## ArUco markers and a follow command

- `MarkerDetector` finds `DICT_4X4_50` markers on the Y plane of the frame. `wrapGray` puts a `cv::Mat`
  header over the camera bytes without copying them.
- `estimateDistanceCm` uses the pinhole model (size in pixels ∝ 1 / distance) with a one-point
  calibration, and returns `std::nullopt` when the distance cannot be computed.
- `followMarker` is a P-controller with a deadband and saturation: a yaw rate that centres the marker
  and a forward speed that holds 1 m. The command is what the drone would ask the flight controller
  for; it is not sent anywhere yet.

`sandbox/day19_aruco.cpp` with marker 7 in front of the camera:

```
30 frames | detect  7.6 ms | sensor->result 20.0 ms | id 7: offset x -0.30 y -0.53, side 302 px
```

## Object detection on the Hailo-8L NPU

- `HailoDetector` runs `yolov8s_h8l.hef` (80 COCO classes) through HailoRT.
- **Errors at the boundary.** HailoRT returns `Expected<T>` instead of throwing, and calling `value()`
  on an error is only an assert, undefined behaviour in a release build. `orThrow` turns every error
  into an exception right where the C++ API is called.
- `parseNmsByClass` decodes the on-chip NMS output: for each class a float count, then that many boxes
  of `(y_min, x_min, y_max, x_max, score)`.
- **Pipeline** in `sandbox/day20_npu.cpp`: the camera thread copies the frame, a worker converts
  I420 → RGB and resizes it to 640×640 with OpenCV, then the NPU runs YOLO.

```
30 fps | prepare  2.2 ms | npu 16.9 ms | sensor->result  32.4 ms | bed 0.91 at (0.45, 0.81)
```

## MAVLink and ArduPilot SITL

- `mavlink.h` is a hand-written MAVLink 2 parser. A real project would use the generated MAVLink
  library; this one exists to see how the bytes look. It finds frames in a datagram that may hold
  several frames and garbage, checks the CRC with each message's `CRC_EXTRA`, reads little-endian
  fields, and restores the trailing zero bytes that MAVLink 2 truncates.
- It decodes HEARTBEAT (mode, armed), ATTITUDE, GLOBAL_POSITION_INT and SYS_STATUS.
- `sandbox/day22_telemetry.cpp` listens on UDP 14550 for ArduCopter SITL (built from source on the
  Pi) and prints a line per second; after 3 s without HEARTBEAT it reports `NO LINK`.

```
GUIDED    | ARMED    | alt  10.0 m | roll  +0.1 pitch  +0.1 yaw   -7.3 deg | 12.31 V 46% | 1/10/5 msg/s | bad CRC 0
```

## MSP to a Betaflight flight controller

- `msp.h` encodes MSP v1 requests and parses replies byte by byte with a state machine
  (`$M>` header, size, command, payload, XOR checksum). After a timeout `reset()` drops the
  half-received frame, so a corrupted size byte cannot swallow the following replies.
- Only read commands are used (API and firmware version, attitude, raw IMU); `MSP_SET_*` commands,
  which change the flight controller's settings, are never sent.
- The parser is tested on real replies recorded from a SpeedyBee F405 V4 (Betaflight 4.5.1).
  `sandbox/day23_msp.cpp` asks for the attitude 10 times a second over USB:

```
roll -172.2  pitch  -10.7  yaw   254 deg | gyro    +0    +0    +0 deg/s | acc z -1950
```

## Ground control station (Qt)

- `gcs/` is a separate CMake project with Qt 6 that builds on the Mac and reuses `src/mavlink.cpp`.
- `TelemetryLink` reads MAVLink datagrams from a `QUdpSocket` on the Qt event loop, without an extra
  thread, and emits a signal per message; `linkLost` fires after 3 s without HEARTBEAT.
- `DroneState` exposes the link state, mode, armed flag, roll/pitch/yaw and altitude as `Q_PROPERTY`s.
  `Main.qml` binds to them: an artificial horizon plus link state, mode, armed state and altitude.
- `gcs_console` prints the same telemetry in a terminal.

## Tests and CI

- `tests/` holds GoogleTest unit tests (GoogleTest is fetched by CMake `FetchContent` and pinned by
  SHA-256): the MSP and UBX parsers, length-prefixed framing, TCP send/receive, the blocking and
  drop-oldest queues, latency percentiles and `UniqueFd`.
- `.github/workflows/ci.yml` builds `portable/` and runs the tests on every push to `master` and every
  pull request: Ubuntu x86-64, Ubuntu arm64 and macOS, with warnings as errors. A separate job runs
  them under AddressSanitizer, UndefinedBehaviorSanitizer and `_GLIBCXX_ASSERTIONS`.
- Camera, GStreamer and Hailo code is not built in CI: the runners have neither the hardware nor the
  libraries. It is checked on the Pi with sandbox tests such as `day17_nal_test`, `day19_marker_test`,
  `day19_follow_test`, `day20_nms_test` and `day22_mavlink_test`.

## Sandbox

Besides the day-by-day steps of the project, `sandbox/` holds C++ exercises:

- **Own versions of standard pieces:** `UniquePtr`, `SharedPtr`/`WeakPtr` with atomic counters,
  `Vector` with the rule of five, a bounded producer-consumer queue, a thread-safe singleton.
- **Debugging:** a dangling `string_view` after vector reallocation, a data race fixed with a mutex,
  an ABBA deadlock fixed with `std::scoped_lock`, reading core dumps.
- **Using C libraries from C++:** RAII over a C SDK and `FILE*`, `extern "C"`, RAII wrappers for FFmpeg
  objects.
- **C++ from Python** with pybind11: a motion detector, and camera frames handed to NumPy without a
  copy (`py::capsule` owns the frame).
