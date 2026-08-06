# Orbbec Body Tracking Container

This workspace build based on [Azure-Kinect-Samples](https://github.com/orbbec/Azure-Kinect-Samples.git) and [OrbbecSDK K4A Wrapper](https://github.com/orbbec/OrbbecSDK-K4A-Wrapper) and includes a script that creates a Docker container from the
Docker Hub image:

```text
nhan456/orbbec-body-tracking:latest
```

## Requirements

- Docker
- NVIDIA Container Toolkit
- Access to the `nhan456/orbbec-body-tracking:latest` Docker Hub image
- An Orbbec camera connected to the host

## Build the container
```bash
git clone git@github.com:norman-nhan/orbbec_body_tracking_ws.git
cd orbbec_body_tracking_ws
docker pull nhan456/orbbec-body-tracking:latest
xhost +local:docker
./build_container.sh
```

Without arguments, the container is named:

```text
orbbec-body-tracking-restored
```

Enter the new container:

```bash
docker exec -it orbbec-body-tracking-restored \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc
```

## Set the container name (Optional)

The first argument is the new container name:

```bash
./build_container.sh <container-name>
```

Example:

```bash
./build_container.sh orbbec-test
docker exec -it orbbec-test \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc
```

## Set the mounted workspace (Optional)

By default, the script mounts the directory containing the script as:

```text
/orbbec_body_tracking_ws
```

Use the `ORBBEC_WS` environment variable to mount another host directory:

```bash
ORBBEC_WS=/absolute/host/path ./build_container.sh <container-name>
```

Example:

```bash
ORBBEC_WS="$HOME/orbbec_body_tracking_ws" \
  ./build_container.sh orbbec-test
```

Confirm the mount from inside the container:

```bash
docker exec -it orbbec-test bash
pwd
ls
```

The expected working directory is:

```text
/orbbec_body_tracking_ws
```

## Allow graphical applications

Before creating the container, allow local Docker containers to use the host
display:

```bash
xhost +local:docker
```

The script passes the host's existing `DISPLAY` environment variable directly
to the container. You do not need to set it manually.


## Build the Azure Kinect Samples
```
# Enter the container
docker exec -it orbbec-body-tracking-restored \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc
# Build the examples
cd ~/Azure-Kinect-Samples
mkdir build && cd build
cmake .. -GNinja
ninja
```

## Run the body tracking example
```
source ~/.container_bashrc
cd ~/Azure-Kinect-Samples/build/bin
./simple_3d_viewer
```

## Container management

List the container:

```bash
docker ps -a --filter name=orbbec
```

Stop it:

```bash
docker stop orbbec-body-tracking-restored
```

Start it again:

```bash
docker start orbbec-body-tracking-restored
```

Enter a running container:

```bash
docker exec -it orbbec-body-tracking-restored \
  bash --rcfile /orbbec_body_tracking_ws/.container_bashrc
```

Remove it:

```bash
docker rm orbbec-body-tracking-restored
```

## Script inputs

| Input | Default | Purpose |
| --- | --- | --- |
| First argument | `orbbec-body-tracking-restored` | Docker container name and hostname |
| `ORBBEC_WS` | Directory containing the script | Host workspace mounted into the container |
| `IMAGE_NAME` | `nhan456/orbbec-body-tracking:latest` | Docker image used to create the container |
