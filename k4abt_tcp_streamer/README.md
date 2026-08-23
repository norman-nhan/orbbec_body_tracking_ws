# K4ABT TCP streamer

This program is the camera-side half of the body-tracking pipeline. It opens
an Orbbec camera through the K4A-compatible SDK, runs K4ABT body tracking, and
sends each tracked-body result over TCP. It deliberately does **not** use ROS
2, which lets it run in the Ubuntu 18 camera container. The ROS 2/OpenArm
container runs the separate receiver and visualizes the received data in RViz.

```text
Orbbec camera -> K4A depth capture -> K4ABT tracker -> this TCP server
                                                        |
                                                        | TCP port 4567
                                                        v
                                             ROS 2 receiver -> /body_frame
                                                             -> /skeleton_markers -> RViz
```

## What it does at runtime

1. Opens camera index `0` and enables depth at NFOV unbinned, 30 FPS. Color is
   disabled because this tracker configuration only needs depth.
2. Creates a K4ABT tracker using the camera's depth calibration.
3. Opens a local interactive 3D point-cloud and skeleton window using the
   same renderer as `simple_3d_viewer`.
4. Listens on `0.0.0.0:4567` by default. `0.0.0.0` means it accepts a TCP
   connection addressed to any of the producer container's interfaces.
5. Accepts one receiver client whenever one connects. It does not start or
   control ROS 2 itself; tracking and the 3D window do not wait for ROS 2.
6. For every tracker result, displays the tracked skeleton, copies the tracked
   people and their 32 joints into
   a fixed binary message and sends that message to the client.
7. If the receiver exits or the network breaks, closes that client and accepts
   a new one later. Capture, tracking, and the 3D window continue.

Press `Ctrl+C` to stop it cleanly, including while it is waiting for a ROS 2
receiver to connect.

## Build

Run this inside the camera container, where the K4A/K4ABT SDK libraries and
CMake package files are available. This camera container uses an older CMake,
so use `cmake ..` from the build directory rather than `cmake -S/-B`:

```bash
# From the host: enter the camera container first.
docker exec -it orbbec-body-tracking-restored \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc

cd /orbbec_body_tracking_ws/k4abt_tcp_streamer
mkdir -p build
cd build
cmake ..
cmake --build . -- -j2
```

The executable is `build/k4abt_tcp_streamer`. The container shell sets
`ORBBEC_ROOT`, which lets CMake find the K4A wrapper required by K4ABT. `-j2`
is intentional: the Ubuntu 18 container can be memory constrained.

## Run

```bash
./build/k4abt_tcp_streamer [mode] [port]
```

Both arguments are optional:

| Argument | Default | Accepted values | Meaning |
| --- | --- | --- | --- |
| `mode` | `CPU` | `CPU`, `GPU_CUDA`, `GPU_TENSORRT` | K4ABT processing backend. CPU is the compatible default for the RTX 5080 with this K4ABT SDK. |
| `port` | `4567` | TCP port number | Port on which the streamer accepts the receiver connection. Usually leave this unchanged. |

Examples:

```bash
# Recommended: CPU tracker on the default TCP port 4567.
./build/k4abt_tcp_streamer

# Explicit CPU mode; this is equivalent to the command above.
./build/k4abt_tcp_streamer CPU

# A non-default port, paired with a receiver configured for 5000.
./build/k4abt_tcp_streamer GPU_CUDA 5000
```

Expected startup output:

```text
K4ABT TCP streamer listening on 0.0.0.0:4567
Waiting for ROS 2 receiver...
Receiver connected
```

`Waiting for ROS 2 receiver...` is normal. It means the camera process is
ready, but no receiver has connected yet. The 3D window still tracks bodies.

## 3D viewer

`K4ABT TCP Streamer` is an interactive point-cloud and skeleton window based
on the repository's `simple_3d_viewer`. It renders the depth-camera point
cloud, colors the pixels assigned to tracked bodies, and overlays the exact
K4ABT skeleton frame that the streamer sends over TCP. Use the mouse to
rotate, pan, and zoom. Close the window or press `Ctrl+C` to stop the
streamer.

The window needs a host display. Before creating the Docker container, run:

```bash
xhost +local:docker
```

## Connect the ROS 2 receiver

Start the receiver in the OpenArm/ROS 2 container after this streamer is
running. With both containers using host networking, the receiver address is
usually `127.0.0.1` and its port is `4567`. With ordinary Docker bridge
networking, the camera-container host gateway is often `172.17.0.1`; verify
the actual network address on your machine instead of assuming it.

The receiver's `server_address` and `server_port` must match this streamer's
reachable address and chosen port. It reconnects automatically, so either side
may be started first.

## TCP message format

The protocol definition is in
[`include/body_frame_protocol.hpp`](include/body_frame_protocol.hpp). It is a
fixed-layout, little-endian, protocol version 1. Each tracker result is sent
as two consecutive writes conceptually, but TCP receivers must treat it as one
byte stream and read exactly the announced number of bytes:

```text
FrameHeader (28 bytes)
Body[body_count] (1,028 bytes each)
```

| Field | Size | Meaning |
| --- | ---: | --- |
| `magic` | 4 bytes | `0x5442344b`; identifies a `K4BT` stream on little-endian machines. |
| `version` | 2 bytes | Protocol version, currently `1`. |
| `header_size` | 2 bytes | Header length, currently `28`. |
| `payload_size` | 4 bytes | Number of body bytes immediately following the header: `body_count * 1028`. |
| `device_timestamp_usec` | 8 bytes | K4ABT device timestamp in microseconds. |
| `sequence` | 4 bytes | Incrementing message number; it wraps naturally after `uint32_t` maximum. |
| `body_count` | 4 bytes | Number of `Body` records in this message, capped at 64. |

Each `Body` begins with a 4-byte persistent K4ABT person `id`, followed by 32
`Joint` records. A joint is 32 bytes:

| Joint field | Size | Units/order |
| --- | ---: | --- |
| `position_mm` | 3 × float | X, Y, Z in millimetres, in the K4A depth-camera coordinate convention. |
| `orientation_wxyz` | 4 × float | Quaternion components in W, X, Y, Z order. |
| `confidence` | 1 byte | K4ABT confidence level. |
| `reserved` | 3 bytes | Always zero; present so every joint occupies 32 bytes. |

The `id` identifies a person across frames while K4ABT continues tracking
them. Do not use the body's index within one message as a persistent ID.

## Important implementation details

- TCP does not preserve message boundaries. `send_all()` exists because one
  `send()` call can transmit only part of the header or payload; receivers must
  similarly keep reading until they have the complete header and payload.
- The streamer sets `TCP_NODELAY` after a client connects to reduce latency for
  small, frequent tracking messages.
- `k4abt::frame` is SDK-owned. The source copies its values into ordinary
  `Body` structures before the frame is released at the end of the loop.
- There is only one active receiver connection. A second receiver cannot get a
  duplicate stream until the active one disconnects.

## Troubleshooting

| Symptom | Likely meaning / next check |
| --- | --- |
| `Waiting for ROS 2 receiver...` never changes | Start the receiver, then verify its address/port can reach this container. |
| `Receiver disconnected` | The receiver stopped, rejected a message, or the network path broke. It is safe to restart the receiver. |
| `Fatal: bind/listen: Address already in use` | Choose another port or stop the process already listening on that port. |
| `mode must be CPU, GPU_CUDA, or GPU_TENSORRT` | Correct the first command-line argument. |
| Tracking does not start | Check camera USB access, the camera is visible to the container, and that the selected K4ABT backend is installed and usable. |
