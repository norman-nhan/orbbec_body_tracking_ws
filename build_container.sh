#!/usr/bin/env bash
set -euo pipefail

## env variables:
IMAGE_NAME="${IMAGE_NAME:-orbbec-body-tracking:ros2-humble}"
CONTAINER_NAME="${1:-orbbec-body-tracking-ros2-humble}"
ORBBEC_WS="${ORBBEC_WS:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)}" # if is not set, use the directory of this script as the workspace
DOCKERFILE="${ORBBEC_WS}/ros2.Dockerfile"
##############

if [[ ! -f "${DOCKERFILE}" ]]; then
    echo "Dockerfile not found: ${DOCKERFILE}" >&2
    exit 1
fi

if docker container inspect "${CONTAINER_NAME}" >/dev/null 2>&1; then
    echo "Container ${CONTAINER_NAME} already exists." >&2
    echo "Remove it first with: docker rm -f ${CONTAINER_NAME}" >&2
    exit 1
fi

docker build \
    --file "${DOCKERFILE}" \
    --tag "${IMAGE_NAME}" \
    "${ORBBEC_WS}"

docker run -dit \
    --name "${CONTAINER_NAME}" \
    --hostname "${CONTAINER_NAME}" \
    --gpus all \
    --network host \
    --privileged \
    -e DISPLAY \
    -e QT_X11_NO_MITSHM=1 \
    -e HOME=/orbbec_body_tracking_ws \
    -e NVIDIA_VISIBLE_DEVICES=all \
    -e NVIDIA_DRIVER_CAPABILITIES=all \
    -e NVIDIA_DISABLE_REQUIRE=1 \
    -v /tmp/.X11-unix:/tmp/.X11-unix \
    -v /dev:/dev \
    -v /run/udev:/run/udev:ro \
    -v "${ORBBEC_WS}:/orbbec_body_tracking_ws" \
    -w /orbbec_body_tracking_ws \
    --entrypoint /bin/bash \
    "${IMAGE_NAME}" \
    --rcfile /orbbec_body_tracking_ws/.container_bashrc

echo "Created ${CONTAINER_NAME} from ${IMAGE_NAME}"
echo "Enter it with: docker exec -it ${CONTAINER_NAME} bash --rcfile /orbbec_body_tracking_ws/.container_bashrc"
echo "In VS Code: Dev Containers: Attach to Running Container..., then select ${CONTAINER_NAME}"
