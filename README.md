# Orbbec Body Tracking Container

This workspace includes a script that creates a Docker container from the
existing snapshot image:

```text
orbbec-body-tracking:snapshot
```

## Requirements

- Docker
- NVIDIA Container Toolkit
- The `orbbec-body-tracking:snapshot` image
- An Orbbec camera connected to the host

## Basic usage

From this workspace:

```bash
xhost +local:docker
./build_container.sh
```

Without arguments, the container is named:

```text
orbbec-body-tracking-restored
```

Enter the new container:

```bash
docker exec -it orbbec-body-tracking-restored bash
```

## Set the container name

The first argument is the new container name:

```bash
./build_container.sh <container-name>
```

Example:

```bash
./build_container.sh orbbec-test
docker exec -it orbbec-test bash
```

## Set the mounted workspace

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

## Combined example

```bash
xhost +local:docker
ORBBEC_WS="$HOME/orbbec_body_tracking_ws" \
./build_container.sh orbbec-demo

docker exec -it orbbec-demo bash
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
docker exec -it orbbec-body-tracking-restored bash
```

Remove it:

```bash
docker rm -f orbbec-body-tracking-restored
```

## Script inputs

| Input | Default | Purpose |
| --- | --- | --- |
| First argument | `orbbec-body-tracking-restored` | Docker container name and hostname |
| `ORBBEC_WS` | Directory containing the script | Host workspace mounted into the container |

The Docker image name is currently fixed in the script as
`orbbec-body-tracking:snapshot`.
