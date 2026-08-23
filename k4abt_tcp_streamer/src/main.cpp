#include <arpa/inet.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <netinet/tcp.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

#include <k4a/k4a.hpp>
#include <k4abt.hpp>

#include <BodyTrackingHelpers.h>
#include <Window3dWrapper.h>

#include "body_frame_protocol.hpp"

namespace
{
// This process is the *producer* half of the split-container setup.  It talks
// to the camera and K4ABT, then sends plain binary BodyFrames over TCP.  It has
// no ROS dependency; the ROS 2 receiver is the TCP client.
volatile std::sig_atomic_t running = 1;

// SIGINT/SIGTERM only change this flag. The normal path below then closes the
// socket, tracker, and camera cleanly instead of doing that work in a signal
// handler.
void stop_handler(int) {running = 0;}

// Closing the 3D window exits through the same cleanup path as Ctrl+C.
int64_t window_close_handler(void *)
{
  running = 0;
  return 1;
}

// Do not request SA_RESTART. In particular, that makes Ctrl+C interrupt the
// blocking accept() while we are waiting for a ROS 2 receiver.
void install_stop_handler(int signal_number)
{
  struct sigaction action {};
  action.sa_handler = stop_handler;
  sigemptyset(&action.sa_mask);
  action.sa_flags = 0;
  if (sigaction(signal_number, &action, nullptr) != 0) {
    throw std::runtime_error("sigaction: " + std::string(std::strerror(errno)));
  }
}

// TCP is a byte stream: one send() is allowed to write only part of a header or
// body payload.  Keep calling it until this complete message has been sent, or
// report a disconnected/error client to the caller.
bool send_all(int socket_fd, const void * data, size_t size)
{
  const auto * bytes = static_cast<const uint8_t *>(data);
  while (size > 0) {
    const ssize_t sent = send(socket_fd, bytes, size, MSG_NOSIGNAL);
    if (sent < 0 && errno == EINTR) {
      // A stop signal interrupted send(). Do not retry and block again.
      if (!running) {
        return false;
      }
      continue;
    }
    if (sent <= 0) {
      return false;
    }
    bytes += sent;
    size -= static_cast<size_t>(sent);
  }
  return true;
}

int open_server(uint16_t port)
{
  // Listen on every network interface (0.0.0.0).  This permits a receiver in a
  // different container to connect; it does not mean the streamer connects to
  // anything by itself.
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    throw std::runtime_error("socket: " + std::string(std::strerror(errno)));
  }
  int reuse = 1;
  // Allow restarting the streamer without waiting for a recently closed port
  // to leave TIME_WAIT.
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(port);
  if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
    listen(fd, 1) != 0)
  {
    const std::string error = std::strerror(errno);
    close(fd);
    throw std::runtime_error("bind/listen: " + error);
  }
  // Do not let a missing ROS 2 client pause camera tracking or the local
  // viewer. The main loop checks this listening socket each frame instead.
  const int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) {
    const std::string error = std::strerror(errno);
    close(fd);
    throw std::runtime_error("fcntl: " + error);
  }
  return fd;
}

int try_accept_client(int server_fd)
{
  const int client = accept(server_fd, nullptr, nullptr);
  if (client >= 0) {
    int no_delay = 1;
    // Frames are small and time-sensitive. Avoid waiting to bundle them with
    // later TCP writes (Nagle's algorithm).
    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, &no_delay, sizeof(no_delay));
    std::cout << "Receiver connected" << std::endl;
    return client;
  }
  if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return -1;
  throw std::runtime_error("accept: " + std::string(std::strerror(errno)));
}

void visualize_bodies(const k4abt::frame & frame, Window3dWrapper & window)
{
  // This is the complete simple_3d_viewer path: draw the depth-camera point
  // cloud, color the pixels belonging to each tracked person, then overlay
  // that person's skeleton. Everything comes from this exact K4ABT frame.
  const k4a::capture capture = frame.get_capture();
  const k4a::image depth_image = capture.get_depth_image();
  const k4a::image body_index_map = frame.get_body_index_map();
  const int pixel_count = depth_image.get_width_pixels() * depth_image.get_height_pixels();
  std::vector<Color> point_cloud_colors(pixel_count, {1.f, 1.f, 1.f, 1.f});
  const uint8_t * body_indices = body_index_map.get_buffer();
  for (int pixel_index = 0; pixel_index < pixel_count; ++pixel_index) {
    const uint8_t body_index = body_indices[pixel_index];
    if (body_index != K4ABT_BODY_INDEX_MAP_BACKGROUND) {
      const uint32_t body_id = frame.get_body_id(body_index);
      point_cloud_colors[pixel_index] = g_bodyColors[body_id % g_bodyColors.size()];
    }
  }
  window.UpdatePointClouds(depth_image.handle(), point_cloud_colors);

  window.CleanJointsAndBones();
  for (uint32_t body_index = 0; body_index < frame.get_num_bodies(); ++body_index) {
    const k4abt_body_t body = frame.get_body(body_index);
    window.AddBody(body, g_bodyColors[body.id % g_bodyColors.size()]);
  }
}
}  // namespace

int main(int argc, char ** argv)
{
  // Usage: ./k4abt_tcp_streamer [CPU|GPU_CUDA|GPU_TENSORRT] [port]
  // The safe defaults are CPU and port 4567, so no arguments are needed for
  // this machine. A GPU mode is explicitly opt-in.
  const std::string mode = argc > 1 ? argv[1] : "CPU";
  const uint16_t port = argc > 2 ? static_cast<uint16_t>(std::stoi(argv[2])) : 4567;

  try {
    install_stop_handler(SIGINT);
    install_stop_handler(SIGTERM);
    const int server = open_server(port);
    std::cout << "K4ABT TCP streamer listening on 0.0.0.0:" << port << std::endl;
    std::cout << "Waiting for ROS 2 receiver; the 3D viewer is active now." << std::endl;

    // K4ABT needs depth, not color.  NFOV unbinned is a useful tracking
    // default: narrower view, higher depth detail, at 30 FPS.
    k4a_device_configuration_t config = K4A_DEVICE_CONFIG_INIT_DISABLE_ALL;
    config.depth_mode = K4A_DEPTH_MODE_NFOV_UNBINNED;
    config.camera_fps = K4A_FRAMES_PER_SECOND_30;
    k4a::device device = k4a::device::open(0);
    device.start_cameras(&config);
    const auto calibration = device.get_calibration(config.depth_mode, config.color_resolution);

    // The camera calibration tells K4ABT how to interpret the depth image.
    // Select an installed K4ABT processing backend from the first argument.
    k4abt_tracker_configuration_t tracker_config = K4ABT_TRACKER_CONFIG_DEFAULT;
    if (mode == "CPU") {
      tracker_config.processing_mode = K4ABT_TRACKER_PROCESSING_MODE_CPU;
    } else if (mode == "GPU_TENSORRT") {
      tracker_config.processing_mode = K4ABT_TRACKER_PROCESSING_MODE_GPU_TENSORRT;
    } else if (mode == "GPU_CUDA") {
      tracker_config.processing_mode = K4ABT_TRACKER_PROCESSING_MODE_GPU_CUDA;
    } else {
      throw std::invalid_argument("mode must be CPU, GPU_CUDA, or GPU_TENSORRT");
    }
    k4abt::tracker tracker = k4abt::tracker::create(calibration, tracker_config);

    Window3dWrapper window;
    // Calibration is needed to turn depth pixels into the full 3D point cloud.
    window.Create("K4ABT TCP Streamer", calibration);
    window.SetCloseCallback(window_close_handler);

    int client = -1;
    uint32_t sequence = 0;
    while (running) {
      if (client < 0) client = try_accept_client(server);
      k4a::capture capture;
      // Capture, enqueue, and pop each have a one-second timeout.  A timeout
      // drops only that iteration; it does not terminate streaming.
      if (!device.get_capture(&capture, std::chrono::milliseconds(1000))) {
        continue;
      }
      if (!tracker.enqueue_capture(capture, std::chrono::milliseconds(1000))) {
        continue;
      }
      k4abt::frame frame = tracker.pop_result(std::chrono::milliseconds(1000));
      if (frame == nullptr) {
        continue;
      }

      visualize_bodies(frame, window);
      window.Render();

      // A K4ABT frame is an SDK-owned, opaque object.  Copy the values needed
      // by the protocol before this loop iteration destroys the frame.
      // The protocol has a fixed safety limit even if the tracker reports more.
      const uint32_t count = std::min(frame.get_num_bodies(), body_stream::MAX_BODIES);
      std::vector<body_stream::Body> bodies(count);
      for (uint32_t body_index = 0; body_index < count; ++body_index) {
        const k4abt_body_t source = frame.get_body(body_index);
        auto & target = bodies[body_index];
        // id is K4ABT's persistent tracked-person ID.  body_index is only this
        // frame's position in K4ABT's list and must not be used as an ID.
        target.id = source.id;
        for (uint32_t joint_index = 0; joint_index < body_stream::JOINT_COUNT; ++joint_index) {
          const auto & joint = source.skeleton.joints[joint_index];
          // K4ABT gives positions in millimetres and quaternion components in
          // WXYZ order.  Copy exactly those bytes into the wire format.
          std::memcpy(target.joints[joint_index].position_mm, joint.position.v, 3 * sizeof(float));
          std::memcpy(target.joints[joint_index].orientation_wxyz, joint.orientation.v, 4 * sizeof(float));
          target.joints[joint_index].confidence = static_cast<uint8_t>(joint.confidence_level);
          std::memset(target.joints[joint_index].reserved, 0, 3);
        }
      }

      // Every TCP message is exactly: 28-byte header, then body_count fixed-
      // size Body records.  See body_frame_protocol.hpp and this folder's
      // README for the layout the receiver must decode.
      body_stream::FrameHeader header{};
      header.magic = body_stream::MAGIC;
      header.version = body_stream::VERSION;
      header.header_size = sizeof(header);
      header.payload_size = count * sizeof(body_stream::Body);
      header.device_timestamp_usec = frame.get_device_timestamp().count();
      header.sequence = sequence++;
      header.body_count = count;

      // Send header first so the receiver knows the number of following body
      // bytes. Without a client, tracking and visualizing continue locally.
      if (client >= 0 && (!send_all(client, &header, sizeof(header)) ||
        (!bodies.empty() && !send_all(client, bodies.data(), header.payload_size))))
      {
        close(client);
        std::cout << "Receiver disconnected" << std::endl;
        client = -1;
      }
    }

    if (client >= 0) close(client);
    window.Delete();
    close(server);
    tracker.shutdown();
    device.stop_cameras();
  } catch (const std::exception & error) {
    std::cerr << "Fatal: " << error.what() << std::endl;
    return 1;
  }
  return 0;
}
