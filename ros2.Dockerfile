# This Dockerfile will build an image with ROS2 Humble and Orbbec Camera Body Tracking SDK installed
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive

# Locale + base tools
RUN apt-get update && apt-get install -y --no-install-recommends \
    locales \
    ca-certificates \
    gnupg2 \
    curl \
    usbutils \
    software-properties-common \
  && locale-gen en_US en_US.UTF-8 \
  && update-locale LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 \
  && add-apt-repository universe \
  && rm -rf /var/lib/apt/lists/*

ENV LANG=en_US.UTF-8
ENV LC_ALL=en_US.UTF-8

# ROS 2 apt repo
RUN curl -sSL https://raw.githubusercontent.com/ros/rosdistro/master/ros.key \
      -o /usr/share/keyrings/ros-archive-keyring.gpg && \
    echo "deb [arch=amd64 signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] \
      http://packages.ros.org/ros2/ubuntu $(. /etc/os-release && echo $UBUNTU_CODENAME) main" \
      > /etc/apt/sources.list.d/ros2.list

# Install ROS 2 and build/runtime tooling used by the K4A samples.
RUN apt-get update && apt-get install -y --no-install-recommends \
    git build-essential cmake ninja-build pkg-config \
    python3 python3-pip python3-vcstool python3-colcon-common-extensions \
    ros-humble-ros-base ros-dev-tools \
    libusb-1.0-0 libgl1-mesa-glx libglib2.0-0 mesa-utils \
    libgl1-mesa-dev mesa-common-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev \
  && rm -rf /var/lib/apt/lists/*

# Microsoft publishes the Linux K4A and K4ABT packages in its Ubuntu 18.04
# repository. These pinned packages are used on Ubuntu 22.04 because K4ABT
# 1.1.2 requires exactly libk4a 1.4.1.
RUN apt-get update \
 && apt-get install -y --no-install-recommends debconf-utils \
 && echo "libk4abt1.1 libk4abt1.1/accept-eula boolean true" \
      | debconf-set-selections \
 && echo "libk4abt1.1 libk4abt1.1/accepted-eula-hash string 03a13b63730639eeb6626d24fd45cf25131ee8e8e0df3f1b63f552269b176e38" \
      | debconf-set-selections \
 && rm -rf /var/lib/apt/lists/*
 
RUN curl -sSL https://packages.microsoft.com/keys/microsoft.asc \
    | gpg --dearmor -o /usr/share/keyrings/microsoft.gpg && \
    echo "deb [arch=amd64 signed-by=/usr/share/keyrings/microsoft.gpg] \
      https://packages.microsoft.com/ubuntu/18.04/prod bionic main" \
      > /etc/apt/sources.list.d/microsoft-prod.list

RUN apt-get update \
 && ACCEPT_EULA=Y apt-get install -y --no-install-recommends --allow-downgrades \
    libk4a1.4=1.4.1 \
    libk4a1.4-dev=1.4.1 \
    libk4abt1.1=1.1.2 \
    libk4abt1.1-dev=1.1.2 \
 && rm -rf /var/lib/apt/lists/*

ENV ROS_DISTRO=humble
RUN echo "source /opt/ros/${ROS_DISTRO}/setup.bash" >> /root/.bashrc

CMD ["/bin/bash"]
