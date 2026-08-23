"""Convert ROS 2 K4ABT body frames into visualization and arm joint data.

Usage:
    ros2 run orbbec_body_tracking_ros2 orbbec_body_tracking_node
    ros2 run orbbec_body_tracking_ros2 orbbec_body_tracking_node --ros-args \
        -p body_frame_topic:=/k4abt/body_frame -p frame_id:=world

Publishes:
    /k4abt/skeleton   visualization_msgs/MarkerArray
    /k4abt/joints     sensor_msgs/PointCloud2

The MarkerArray draws joints as spheres and Kinect skeleton connections
as line segments, which can be displayed directly in RViz2.
"""

import math
import struct

import rclpy
from rclpy.node import Node

from geometry_msgs.msg import Point
from orbbec_body_tracking_msgs.msg import BodyFrame
from sensor_msgs.msg import JointState, PointCloud2, PointField
from std_msgs.msg import Header
from visualization_msgs.msg import Marker, MarkerArray


JOINT_COUNT = 32

# Azure Kinect Body Tracking SDK joint indices.
# These are used to draw the skeleton.
JOINTS = {
    "PELVIS": 0,
    "SPINE_NAVEL": 1,
    "SPINE_CHEST": 2,
    "NECK": 3,
    "CLAVICLE_LEFT": 4,
    "SHOULDER_LEFT": 5,
    "ELBOW_LEFT": 6,
    "WRIST_LEFT": 7,
    "HAND_LEFT": 8,
    "HANDTIP_LEFT": 9,
    "THUMB_LEFT": 10,
    "CLAVICLE_RIGHT": 11,
    "SHOULDER_RIGHT": 12,
    "ELBOW_RIGHT": 13,
    "WRIST_RIGHT": 14,
    "HAND_RIGHT": 15,
    "HANDTIP_RIGHT": 16,
    "THUMB_RIGHT": 17,
    "HIP_LEFT": 18,
    "KNEE_LEFT": 19,
    "ANKLE_LEFT": 20,
    "FOOT_LEFT": 21,
    "HIP_RIGHT": 22,
    "KNEE_RIGHT": 23,
    "ANKLE_RIGHT": 24,
    "FOOT_RIGHT": 25,
    "HEAD": 26,
    "NOSE": 27,
    "EYE_LEFT": 28,
    "EAR_LEFT": 29,
    "EYE_RIGHT": 30,
    "EAR_RIGHT": 31,
}

# Parent-child connections for the Azure Kinect skeleton.
BONES = [
    (0, 1), (1, 2), (2, 3), (3, 26),       # spine/head
    (2, 4), (4, 5), (5, 6), (6, 7), (7, 8), (8, 9), (8, 10),
    (2, 11), (11, 12), (12, 13), (13, 14), (14, 15), (15, 16), (15, 17),
    (0, 18), (18, 19), (19, 20), (20, 21),
    (0, 22), (22, 23), (23, 24), (24, 25),
    (26, 27), (26, 28), (28, 29), (26, 30), (30, 31),
]

ARM_JOINTS = {
    "left": (JOINTS["SHOULDER_LEFT"], JOINTS["ELBOW_LEFT"], JOINTS["WRIST_LEFT"]),
    "right": (JOINTS["SHOULDER_RIGHT"], JOINTS["ELBOW_RIGHT"], JOINTS["WRIST_RIGHT"]),
}

ARM_JOINT_STATE_NAMES = [
    "left_shoulder_flex_ext",
    "left_shoulder_abd_add",
    "left_shoulder_int_ext",
    "left_elbow_flex_ext",
    "left_forearm_pron_sup",
    "left_wrist_flex_ext",
    "left_wrist_rad_uln",
    "right_shoulder_flex_ext",
    "right_shoulder_abd_add",
    "right_shoulder_int_ext",
    "right_elbow_flex_ext",
    "right_forearm_pron_sup",
    "right_wrist_flex_ext",
    "right_wrist_rad_uln",
]


def quat_normalize(quaternion):
    w, x, y, z = quaternion
    magnitude = math.sqrt(w * w + x * x + y * y + z * z)
    if magnitude < 1e-8:
        return (1.0, 0.0, 0.0, 0.0)
    return (w / magnitude, x / magnitude, y / magnitude, z / magnitude)


def k4abt_quat_to_eskin(quaternion):
    """Rebase a K4ABT joint orientation into the eSkin coordinate basis.

    K4ABT depth coordinates are X right, Y down, Z forward.  The eSkin angle
    algorithm uses X backward, Y down, Z left.  Because this basis change
    includes a reflection, the quaternion vector part transforms as an axial
    vector: det(C) * C * (x, y, z) = (z, -y, x).
    """
    w, x, y, z = quat_normalize(quaternion)
    return (w, z, -y, x)


def quat_multiply(first, second):
    w1, x1, y1, z1 = first
    w2, x2, y2, z2 = second
    return (
        w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2,
        w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
        w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
        w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2,
    )


def relative_quat(parent, child):
    w, x, y, z = quat_normalize(parent)
    return quat_normalize(quat_multiply((w, -x, -y, -z), quat_normalize(child)))


def rotate_vector_by_quat(quaternion, vector):
    w, x, y, z = quat_normalize(quaternion)
    vx, vy, vz = vector
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + (y * tz - z * ty),
        vy + w * ty + (z * tx - x * tz),
        vz + w * tz + (x * ty - y * tx),
    )


def quat_to_euler_zyx(quaternion):
    w, x, y, z = quat_normalize(quaternion)
    roll = math.atan2(2.0 * (w * x + y * z), 1.0 - 2.0 * (x * x + y * y))
    pitch = math.asin(max(-1.0, min(1.0, 2.0 * (w * y - z * x))))
    yaw = math.atan2(2.0 * (w * z + x * y), 1.0 - 2.0 * (y * y + z * z))
    return roll, pitch, yaw


def wrap_angle(angle):
    return math.atan2(math.sin(angle), math.cos(angle))


def vector_angle(first, second):
    first_norm = math.sqrt(sum(component * component for component in first))
    second_norm = math.sqrt(sum(component * component for component in second))
    if first_norm < 1e-8 or second_norm < 1e-8:
        return 0.0
    cosine = sum(a * b for a, b in zip(first, second)) / (first_norm * second_norm)
    return math.acos(max(-1.0, min(1.0, cosine)))


def twist_angle(quaternion, axis):
    axis_norm = math.sqrt(sum(component * component for component in axis))
    if axis_norm < 1e-8:
        return 0.0
    axis = tuple(component / axis_norm for component in axis)
    w, x, y, z = quat_normalize(quaternion)
    projection = x * axis[0] + y * axis[1] + z * axis[2]
    return wrap_angle(2.0 * math.atan2(projection, w))


def center_joints_on_pelvis(joints):
    """Return pelvis-relative positions in ROS robot axes, in millimetres."""
    pelvis_position = joints[JOINTS["PELVIS"]]["position"]

    def camera_relative_to_robot(position):
        # K4ABT depth coordinates: X right, Y down, Z forward.
        # OpenArm's forward direction is opposite the camera's forward axis.
        # Rotate 180 degrees about Z: X backward, Y right, Z up.
        x_right, y_down, z_forward = (
            coordinate - pelvis_coordinate
            for coordinate, pelvis_coordinate in zip(position, pelvis_position)
        )
        return (-z_forward, x_right, -y_down)

    return [
        {
            "position": camera_relative_to_robot(joint["position"]),
            "orientation": joint["orientation"],
            "confidence": joint["confidence"],
        }
        for joint in joints
    ]


def arm_angles_from_joints(joints, side, references):
    """Apply the eSkin arm-angle algorithm to K4ABT joints, in radians."""
    shoulder_index, elbow_index, wrist_index = ARM_JOINTS[side]
    pelvis_quat = k4abt_quat_to_eskin(
        joints[JOINTS["PELVIS"]]["orientation"]
    )
    shoulder_quat = k4abt_quat_to_eskin(
        joints[shoulder_index]["orientation"]
    )
    elbow_quat = k4abt_quat_to_eskin(
        joints[elbow_index]["orientation"]
    )
    wrist_quat = k4abt_quat_to_eskin(
        joints[wrist_index]["orientation"]
    )

    shoulder_relative = relative_quat(pelvis_quat, shoulder_quat)
    elbow_relative = relative_quat(pelvis_quat, elbow_quat)
    roll, pitch, yaw = quat_to_euler_zyx(shoulder_relative)

    shoulder_flex_ext = yaw
    shoulder_abd_add = -roll if side == "right" else roll
    shoulder_int_ext = -pitch

    # This follows the established eSkin conversion: joint orientations are
    # compared through each segment's local Y axis.
    upper_axis = rotate_vector_by_quat(shoulder_relative, (0.0, 1.0, 0.0))
    forearm_axis = rotate_vector_by_quat(elbow_relative, (0.0, 1.0, 0.0))
    elbow_flex_ext = vector_angle(upper_axis, forearm_axis)
    if side == "left":
        elbow_flex_ext = -elbow_flex_ext

    elbow_relative_to_shoulder = relative_quat(shoulder_quat, elbow_quat)
    wrist_relative_to_elbow = relative_quat(elbow_quat, wrist_quat)
    if references[side]["elbow"] is None:
        references[side]["elbow"] = elbow_relative_to_shoulder
        references[side]["wrist"] = wrist_relative_to_elbow

    forearm_motion = relative_quat(
        references[side]["elbow"], elbow_relative_to_shoulder
    )
    wrist_motion = relative_quat(
        references[side]["wrist"], wrist_relative_to_elbow
    )
    forearm_pron_sup = twist_angle(forearm_motion, (0.0, 1.0, 0.0))
    wrist_roll, _wrist_pitch, wrist_yaw = quat_to_euler_zyx(wrist_motion)

    if side == "left":
        forearm_pron_sup = -forearm_pron_sup

    return (
        shoulder_flex_ext,
        shoulder_abd_add,
        shoulder_int_ext,
        elbow_flex_ext,
        forearm_pron_sup,
        wrist_roll,
        wrist_yaw,
    )


class BodyTrackingNode(Node):
    def __init__(self):
        super().__init__("orbbec_body_tracking_node")

        self.declare_parameter("body_frame_topic", "/k4abt/body_frame")
        self.declare_parameter("frame_id", "world")
        self.declare_parameter(
            "arm_joint_topic", "/body_tracking/upper_body_joint_states"
        )
        self.declare_parameter("control_body_id", -1)

        self.body_frame_topic = str(self.get_parameter("body_frame_topic").value)
        self.frame_id = str(self.get_parameter("frame_id").value)
        self.arm_joint_topic = self.get_parameter("arm_joint_topic").value
        self.control_body_id = int(self.get_parameter("control_body_id").value)
        self.active_control_body_id = None
        self.arm_references = {
            "left": {"elbow": None, "wrist": None},
            "right": {"elbow": None, "wrist": None},
        }

        self.marker_pub = self.create_publisher(
            MarkerArray,
            "/k4abt/skeleton",
            10,
        )

        self.point_pub = self.create_publisher(
            PointCloud2,
            "/k4abt/joints",
            10,
        )

        self.arm_joint_pub = self.create_publisher(
            JointState,
            self.arm_joint_topic,
            10,
        )

        self.body_frame_sub = self.create_subscription(
            BodyFrame,
            self.body_frame_topic,
            self.body_frame_callback,
            10,
        )

        self.get_logger().info(
            f"Subscribing to K4ABT body frames on {self.body_frame_topic}"
        )
        self.get_logger().info(
            f"Publishing eSkin-compatible arm data on {self.arm_joint_topic}"
        )

    def body_frame_callback(self, message):
        """Adapt the typed ROS message to the established processing format."""
        bodies = []
        for body in message.bodies:
            joints = [
                {
                    "position": (
                        joint.position.x,
                        joint.position.y,
                        joint.position.z,
                    ),
                    # K4ABT calculations in this file use WXYZ order.
                    "orientation": (
                        joint.orientation.w,
                        joint.orientation.x,
                        joint.orientation.y,
                        joint.orientation.z,
                    ),
                    "confidence": int(joint.confidence),
                }
                for joint in body.joints
            ]
            if len(joints) != JOINT_COUNT:
                self.get_logger().error(
                    f"Ignoring body {body.id}: expected {JOINT_COUNT} joints, "
                    f"received {len(joints)}"
                )
                continue
            bodies.append({"id": body.id, "joints": joints})

        self.publish_frame({
            "timestamp_usec": message.device_timestamp_usec,
            "sequence": message.sequence,
            "bodies": bodies,
        })

    def select_control_body(self, bodies):
        """Lock arm control to one tracked body so it cannot switch people."""
        by_id = {body["id"]: body for body in bodies}

        if self.control_body_id >= 0:
            return by_id.get(self.control_body_id)

        if self.active_control_body_id is None and bodies:
            self.active_control_body_id = bodies[0]["id"]
            self.get_logger().info(
                f"Locked arm control to K4ABT body ID {self.active_control_body_id}"
            )

        return by_id.get(self.active_control_body_id)

    def publish_arm_joint_state(self, bodies, stamp):
        body = self.select_control_body(bodies)
        if body is None:
            return

        left_angles = arm_angles_from_joints(body["joints"], "left", self.arm_references)
        right_angles = arm_angles_from_joints(body["joints"], "right", self.arm_references)
        # self.get_logger().info(f'left_angles: {left_angles}, right_angles: {right_angles}')

        message = JointState()
        message.header.stamp = stamp
        message.header.frame_id = ""
        message.name = ARM_JOINT_STATE_NAMES
        message.position = [*left_angles, *right_angles]
        # self.get_logger().info(f"Publishing arm joint state: {message.position}")
        self.arm_joint_pub.publish(message)

    def publish_frame(self, frame):
        # The ROS body-frame message carries camera/depth-frame millimetres. For a legless
        # robot, publish every pose at its own pelvis with X opposite camera
        # forward, Y camera-right, and Z up. Orientations remain in the
        # original K4ABT camera frame.
        centered_bodies = [
            {
                "id": body["id"],
                "joints": center_joints_on_pelvis(body["joints"]),
            }
            for body in frame["bodies"]
        ]

        # ROS visualization is easier to use in metres.
        markers = MarkerArray()

        # MarkerArray does not remove markers omitted from a later message.
        # Clear the prior frame first so an empty K4ABT frame removes the last
        # visible skeleton, and a changed tracked-body ID cannot leave a ghost.
        clear_markers = Marker()
        clear_markers.action = Marker.DELETEALL
        markers.markers.append(clear_markers)

        stamp = self.get_clock().now().to_msg()

        marker_id = 0

        for body in centered_bodies:
            joints = body["joints"]

            # Joint spheres
            for joint_index, joint in enumerate(joints):
                x_mm, y_mm, z_mm = joint["position"]

                marker = Marker()
                marker.header.frame_id = self.frame_id
                marker.header.stamp = stamp
                marker.ns = f"body_{body['id']}_joints"
                marker.id = marker_id
                marker_id += 1

                marker.type = Marker.SPHERE
                marker.action = Marker.ADD

                marker.pose.position.x = x_mm / 1000.0
                marker.pose.position.y = y_mm / 1000.0
                marker.pose.position.z = z_mm / 1000.0

                marker.pose.orientation.w = 1.0

                marker.scale.x = 0.06
                marker.scale.y = 0.06
                marker.scale.z = 0.06

                marker.color.a = 1.0
                marker.color.r = 1.0
                marker.color.g = 1.0
                marker.color.b = 1.0

                # Low-confidence joints are made smaller.
                if joint["confidence"] == 0:
                    marker.scale.x = 0.025
                    marker.scale.y = 0.025
                    marker.scale.z = 0.025
                    marker.color.a = 0.3

                markers.markers.append(marker)

            # Skeleton bones
            for a, b in BONES:
                ax, ay, az = joints[a]["position"]
                bx, by, bz = joints[b]["position"]

                marker = Marker()
                marker.header.frame_id = self.frame_id
                marker.header.stamp = stamp
                marker.ns = f"body_{body['id']}_bones"
                marker.id = marker_id
                marker_id += 1

                marker.type = Marker.LINE_LIST
                marker.action = Marker.ADD

                marker.scale.x = 0.025

                marker.color.a = 1.0
                marker.color.r = 0.2
                marker.color.g = 1.0
                marker.color.b = 0.2

                p1 = Point()
                p1.x = ax / 1000.0
                p1.y = ay / 1000.0
                p1.z = az / 1000.0

                p2 = Point()
                p2.x = bx / 1000.0
                p2.y = by / 1000.0
                p2.z = bz / 1000.0

                marker.points.append(p1)
                marker.points.append(p2)

                markers.markers.append(marker)

        self.marker_pub.publish(markers)

        # Publish all joints as PointCloud2 as well.
        points = []

        for body in centered_bodies:
            for joint in body["joints"]:
                x, y, z = joint["position"]
                points.append((x / 1000.0, y / 1000.0, z / 1000.0))

        self.publish_pointcloud(points, stamp)
        self.publish_arm_joint_state(frame["bodies"], stamp)

    def publish_pointcloud(self, points, stamp):
        msg = PointCloud2()

        msg.header = Header()
        msg.header.stamp = stamp
        msg.header.frame_id = self.frame_id

        msg.height = 1
        msg.width = len(points)

        msg.fields = [
            PointField(
                name="x",
                offset=0,
                datatype=PointField.FLOAT32,
                count=1,
            ),
            PointField(
                name="y",
                offset=4,
                datatype=PointField.FLOAT32,
                count=1,
            ),
            PointField(
                name="z",
                offset=8,
                datatype=PointField.FLOAT32,
                count=1,
            ),
        ]

        msg.is_bigendian = False
        msg.point_step = 12
        msg.row_step = msg.point_step * msg.width
        msg.is_dense = True

        msg.data = b"".join(
            struct.pack("<3f", x, y, z)
            for x, y, z in points
        )

        self.point_pub.publish(msg)


def main(args=None):
    rclpy.init(args=args)

    node = BodyTrackingNode()

    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
