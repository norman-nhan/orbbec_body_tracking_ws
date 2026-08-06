#!/usr/bin/env bash
set -euo pipefail

IMAGE_NAME="${IMAGE_NAME:-nhan456/orbbec-body-tracking:latest}"
CONTAINER_NAME="${1:-orbbec-body-tracking-restored}"
ORBBEC_WS="${ORBBEC_WS:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)}"

docker run -dit \
    --name "${CONTAINER_NAME}" \
    --hostname "${CONTAINER_NAME}" \
    --runtime=nvidia \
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
