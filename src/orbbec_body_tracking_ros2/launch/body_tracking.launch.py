from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    return LaunchDescription([
        Node(
            package="k4abt_ros2_publisher",
            executable="k4abt_ros2_publisher_node",
            name="k4abt_ros2_publisher",
            parameters=[{
                "body_frame_topic": "/k4abt/body_frame",
                "depth_image_topic": "/k4abt/depth_image",
                "body_index_map_topic": "/k4abt/body_index_map",
                "processing_mode": "CPU",
            }],
            output="screen",
        ),
        Node(
            package="orbbec_body_tracking_ros2",
            executable="orbbec_body_tracking_node",
            name="orbbec_body_tracking_node",
            parameters=[{
                "body_frame_topic": "/k4abt/body_frame",
                "frame_id": "world",
            }],
            output="screen",
        ),
    ])
