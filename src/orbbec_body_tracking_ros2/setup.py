from glob import glob

from setuptools import setup


package_name = "orbbec_body_tracking_ros2"


setup(
    name=package_name,
    version="0.1.0",
    py_modules=["body_tracking_node"],
    data_files=[
        ("share/ament_index/resource_index/packages", ["resource/" + package_name]),
        ("share/" + package_name, ["package.xml"]),
        ("share/" + package_name + "/launch", glob("launch/*.launch.py")),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="OpenArm user",
    maintainer_email="user@example.com",
    description="Convert K4ABT ROS 2 body frames into visualization and arm joint data.",
    license="Apache-2.0",
    entry_points={
        "console_scripts": [
            "orbbec_body_tracking_node = body_tracking_node:main",
        ],
    },
)
