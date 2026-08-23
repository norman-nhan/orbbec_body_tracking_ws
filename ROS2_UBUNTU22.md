# ROS 2 Humble + K4ABT on Ubuntu 22.04

`ros2.Dockerfile` builds an Ubuntu 22.04 image containing:

- ROS 2 Humble Desktop
- Azure Kinect Sensor SDK 1.4.1
- Azure Kinect Body Tracking SDK 1.1.2
- the compiler, Ninja, X11, OpenGL, and USB dependencies used by the Azure
  Kinect samples

The Microsoft Ubuntu 18.04 package repository is intentional. Microsoft does
not publish separate Jammy K4ABT packages, and K4ABT 1.1.2 requires exactly
Sensor SDK 1.4.1. The Dockerfile pre-accepts the K4ABT EULA for its
noninteractive package installation.

## Build the image

The normal launcher builds the image from `ros2.Dockerfile`, mounts this
workspace, and creates the container. Run on the host:

```bash
cd /home/tomtom/orbbec_body_tracking_ws
xhost +local:docker
./build_container.sh
```

The default image is `orbbec-body-tracking:ros2-humble` and the default
container is `orbbec-body-tracking-ros2-humble`.

Verify the pinned packages:

```bash
docker run --rm orbbec-body-tracking:ros2-humble \
  dpkg-query -W \
    libk4a1.4 libk4a1.4-dev \
    libk4abt1.1 libk4abt1.1-dev
```

Expected versions are `1.4.1` for both K4A packages and `1.1.2` for both
K4ABT packages.

If a container with that name already exists, either continue using it or
remove it explicitly before recreating it:

```bash
docker rm -f orbbec-body-tracking-ros2-humble
```

Enter the running container:

```bash
docker exec -it orbbec-body-tracking-ros2-humble bash
```

## Build `simple_3d_viewer`

Inside the container:

```bash
cd /orbbec_body_tracking_ws/Azure-Kinect-Samples
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target simple_3d_viewer --parallel 2
```

## Select the Orbbec K4A wrapper

The Microsoft K4A development package is required to install and link K4ABT,
but the Femto Bolt must use Orbbec's K4A wrapper at runtime:

```bash
export ORBBEC_ROOT=/orbbec_body_tracking_ws/OrbbecSDK_K4A_Wrapper_v2.0.12_linux_202605090945
export LD_LIBRARY_PATH="${ORBBEC_ROOT}/lib:/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

ldd /orbbec_body_tracking_ws/Azure-Kinect-Samples/build/bin/simple_3d_viewer \
  | grep -E 'k4a|k4abt|Orbbec'
```

The `libk4a` and `libk4arecord` lines must point into `${ORBBEC_ROOT}/lib`, and
`libOrbbecSDK.so.2` must appear in the output.

## Run the viewer

On the current RTX 5080 system, use CPU tracking:

```bash
cd /orbbec_body_tracking_ws/Azure-Kinect-Samples/build/bin
./simple_3d_viewer WFOV_BINNED CPU
```
> [!NOTE]
> I tried to upgrade from ubuntu18 to ubuntu22 but still cannot make GPU runtime mode works. 
> **Reason**: GPU Incompality! The model runtime binaries is built on cuda 11 which is incompatible on rtx 50x series.

## ROS 2 shell

The image automatically sources ROS 2 Humble in an interactive Bash shell. It
does not clone or build an Azure Kinect ROS driver. To source ROS explicitly:

```bash
source /opt/ros/humble/setup.bash
ros2 --help
```
