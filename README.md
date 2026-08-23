# Orbbec Body Tracking on Ubuntu 22.04

This workspace runs the Orbbec K4A wrapper and Azure Kinect Body Tracking SDK
1.1.2 directly in a ROS 2 Humble container. K4ABT frames are now published on
`/k4abt/body_frame`; the body-tracking node subscribes to that ROS topic and no
longer connects to `k4abt_tcp_streamer`.

## 1. Build and create the container

On the remote Ubuntu host:

```bash
cd /home/tomtom/orbbec_body_tracking_ws
xhost +local:docker
./build_container.sh
```

Enter it:

```bash
docker exec -it orbbec-body-tracking-ros2-humble \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc
```

## 2. Build the ROS 2 workspace

Inside the container:

```bash
cd /orbbec_body_tracking_ws
source /opt/ros/humble/setup.bash
colcon build --symlink-install
source install/setup.bash
```

## 3. Start direct body tracking

Inside the container:

```bash
ros2 launch orbbec_body_tracking_ros2 body_tracking.launch.py
```

That launch starts:

- `k4abt_ros2_publisher`: owns the Orbbec camera, runs K4ABT, and publishes
  `/k4abt/body_frame`, the tracking input on `/k4abt/depth_image` (`16UC1`),
  and the tracking segmentation on `/k4abt/body_index_map` (`mono8`).
- `orbbec_body_tracking_node`: publishes `/k4abt/skeleton`, `/k4abt/joints`,
  and `/body_tracking/upper_body_joint_states`.

Check that frames and converted output exist:

```bash
ros2 topic hz /k4abt/body_frame
ros2 topic hz /k4abt/depth_image
ros2 topic hz /k4abt/body_index_map
ros2 topic echo /body_tracking/upper_body_joint_states --once
```

Display the tracking result with RViz2's Image display, or run:

```bash
ros2 run rqt_image_view rqt_image_view /k4abt/body_index_map
```

In the body-index map, `255` is background and values `0` through `5`
identify tracked bodies within that frame.

Only one process can own the camera. Stop `simple_3d_viewer` and the legacy
`k4abt_tcp_streamer` before starting this launch file.

> [!NOTE]
> The launch file deliberately uses `processing_mode:=CPU`. K4ABT 1.1.2's proprietary CUDA kernels do not contain code for the RTX 5080 (SM 120).
> You can override the parameter, but the known result on this GPU is
> `cudaErrorNoKernelImageForDevice`. Example:
> ```
> Non-zero status code returned while running Mul node. Name:'lambda_1/mul' Status Message: CUDA error cudaErrorNoKernelImageForDevice:no kernel image is available for execution on the device
> 2026-08-23 12:21:25.170891949 [E:onnxruntime:, sequential_executor.cc:346 Execute] Non-zero status code returned while running Mul node. Name:'lambda_1/mul' Status Message: CUDA error cudaErrorNoKernelImageForDevice:no kernel image is available for execution on the device
> ```

To run the two nodes separately:

```bash
ros2 run k4abt_ros2_publisher k4abt_ros2_publisher_node --ros-args \
  -p processing_mode:=CPU
ros2 run orbbec_body_tracking_ros2 orbbec_body_tracking_node
```

The `k4abt_tcp_streamer/` directory is retained only as a legacy reference. It
is not built or used by the direct ROS 2 launch.
