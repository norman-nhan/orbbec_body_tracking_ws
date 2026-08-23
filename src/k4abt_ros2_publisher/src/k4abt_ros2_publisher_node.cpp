#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include <k4a/k4a.hpp>
#include <k4abt.hpp>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/image_encodings.hpp>
#include <sensor_msgs/msg/image.hpp>

#include "orbbec_body_tracking_msgs/msg/body_frame.hpp"

namespace
{
constexpr uint32_t kJointCount = 32;
constexpr uint32_t kMaxBodies = 64;

sensor_msgs::msg::Image image_message(
  const k4a::image & source, const std_msgs::msg::Header & header,
  const std::string & encoding)
{
  sensor_msgs::msg::Image message;
  message.header = header;
  message.height = static_cast<uint32_t>(source.get_height_pixels());
  message.width = static_cast<uint32_t>(source.get_width_pixels());
  message.encoding = encoding;
  message.is_bigendian = false;
  message.step = static_cast<uint32_t>(source.get_stride_bytes());
  const size_t byte_count = static_cast<size_t>(message.step) * message.height;
  message.data.assign(source.get_buffer(), source.get_buffer() + byte_count);
  return message;
}

k4abt_tracker_processing_mode_t processing_mode_from_string(const std::string & mode)
{
  if (mode == "CPU") {
    return K4ABT_TRACKER_PROCESSING_MODE_CPU;
  }
  if (mode == "GPU_CUDA") {
    return K4ABT_TRACKER_PROCESSING_MODE_GPU_CUDA;
  }
  if (mode == "GPU_TENSORRT") {
    return K4ABT_TRACKER_PROCESSING_MODE_GPU_TENSORRT;
  }
  throw std::invalid_argument(
          "processing_mode must be CPU, GPU_CUDA, or GPU_TENSORRT");
}
}  // namespace

class K4ABTRos2Publisher : public rclcpp::Node
{
public:
  K4ABTRos2Publisher()
  : Node("k4abt_ros2_publisher"), running_(true)
  {
    topic_ = declare_parameter<std::string>("body_frame_topic", "/k4abt/body_frame");
    depth_image_topic_ =
      declare_parameter<std::string>("depth_image_topic", "/k4abt/depth_image");
    body_index_map_topic_ =
      declare_parameter<std::string>("body_index_map_topic", "/k4abt/body_index_map");
    frame_id_ = declare_parameter<std::string>("frame_id", "k4abt_depth_camera");
    processing_mode_ = declare_parameter<std::string>("processing_mode", "CPU");
    camera_index_ = declare_parameter<int>("camera_index", 0);

    publisher_ = create_publisher<orbbec_body_tracking_msgs::msg::BodyFrame>(topic_, 10);
    depth_image_publisher_ =
      create_publisher<sensor_msgs::msg::Image>(depth_image_topic_, 10);
    body_index_map_publisher_ =
      create_publisher<sensor_msgs::msg::Image>(body_index_map_topic_, 10);

    RCLCPP_INFO(
      get_logger(), "Publishing direct K4ABT body frames on %s using %s",
      topic_.c_str(), processing_mode_.c_str());
    RCLCPP_INFO(
      get_logger(), "Publishing depth image on %s and body index map on %s",
      depth_image_topic_.c_str(), body_index_map_topic_.c_str());
    worker_ = std::thread(&K4ABTRos2Publisher::capture_loop, this);
  }

  ~K4ABTRos2Publisher() override
  {
    running_.store(false);
    if (worker_.joinable()) {
      worker_.join();
    }
  }

private:
  void capture_loop()
  {
    try {
      // Keep the same verified camera settings as simple_3d_viewer.
      k4a_device_configuration_t camera_config = K4A_DEVICE_CONFIG_INIT_DISABLE_ALL;
      camera_config.depth_mode = K4A_DEPTH_MODE_NFOV_UNBINNED;
      camera_config.camera_fps = K4A_FRAMES_PER_SECOND_30;

      k4a::device device = k4a::device::open(static_cast<uint32_t>(camera_index_));
      device.start_cameras(&camera_config);
      const auto calibration =
        device.get_calibration(camera_config.depth_mode, camera_config.color_resolution);

      k4abt_tracker_configuration_t tracker_config = K4ABT_TRACKER_CONFIG_DEFAULT;
      tracker_config.processing_mode = processing_mode_from_string(processing_mode_);
      k4abt::tracker tracker = k4abt::tracker::create(calibration, tracker_config);

      uint32_t sequence = 0;
      while (running_.load() && rclcpp::ok()) {
        k4a::capture capture;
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

        orbbec_body_tracking_msgs::msg::BodyFrame message;
        message.header.stamp = now();
        message.header.frame_id = frame_id_;
        message.sequence = sequence++;

        const k4a::image depth_image = frame.get_capture().get_depth_image();
        if (depth_image != nullptr) {
          message.device_timestamp_usec =
            static_cast<uint64_t>(depth_image.get_device_timestamp().count());
          depth_image_publisher_->publish(image_message(
            depth_image, message.header, sensor_msgs::image_encodings::TYPE_16UC1));
        }

        const k4a::image body_index_map = frame.get_body_index_map();
        if (body_index_map != nullptr) {
          body_index_map_publisher_->publish(image_message(
            body_index_map, message.header, sensor_msgs::image_encodings::MONO8));
        }

        const uint32_t body_count = std::min(frame.get_num_bodies(), kMaxBodies);
        message.bodies.resize(body_count);
        for (uint32_t body_index = 0; body_index < body_count; ++body_index) {
          const k4abt_body_t source = frame.get_body(body_index);
          auto & target = message.bodies[body_index];
          // source.id is persistent across frames; body_index is not.
          target.id = source.id;

          for (uint32_t joint_index = 0; joint_index < kJointCount; ++joint_index) {
            const auto & source_joint = source.skeleton.joints[joint_index];
            auto & target_joint = target.joints[joint_index];

            // Preserve the old streamer's millimetres and quaternion values.
            target_joint.position.x = source_joint.position.v[0];
            target_joint.position.y = source_joint.position.v[1];
            target_joint.position.z = source_joint.position.v[2];
            target_joint.orientation.w = source_joint.orientation.v[0];
            target_joint.orientation.x = source_joint.orientation.v[1];
            target_joint.orientation.y = source_joint.orientation.v[2];
            target_joint.orientation.z = source_joint.orientation.v[3];
            target_joint.confidence =
              static_cast<uint8_t>(source_joint.confidence_level);
          }
        }

        publisher_->publish(message);
      }

      tracker.shutdown();
      device.stop_cameras();
    } catch (const std::exception & error) {
      RCLCPP_FATAL(get_logger(), "K4ABT capture stopped: %s", error.what());
      running_.store(false);
      rclcpp::shutdown();
    }
  }

  std::atomic_bool running_;
  std::thread worker_;
  std::string topic_;
  std::string depth_image_topic_;
  std::string body_index_map_topic_;
  std::string frame_id_;
  std::string processing_mode_;
  int camera_index_;
  rclcpp::Publisher<orbbec_body_tracking_msgs::msg::BodyFrame>::SharedPtr publisher_;
  rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr depth_image_publisher_;
  rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr body_index_map_publisher_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<K4ABTRos2Publisher>();
  rclcpp::spin(node);
  node.reset();
  if (rclcpp::ok()) {
    rclcpp::shutdown();
  }
  return 0;
}
