#pragma once

#include <cstdint>

namespace body_stream
{
constexpr uint32_t MAGIC = 0x5442344b;  // "K4BT" on the wire (little-endian).
constexpr uint16_t VERSION = 1;
constexpr uint32_t JOINT_COUNT = 32;
constexpr uint32_t MAX_BODIES = 64;

#pragma pack(push, 1)
struct FrameHeader
{
  uint32_t magic;
  uint16_t version;
  uint16_t header_size;
  uint32_t payload_size;
  uint64_t device_timestamp_usec;
  uint32_t sequence;
  uint32_t body_count;
};

struct Joint
{
  float position_mm[3];
  float orientation_wxyz[4];
  uint8_t confidence;
  uint8_t reserved[3];
};

struct Body
{
  uint32_t id;
  Joint joints[JOINT_COUNT];
};
#pragma pack(pop)

static_assert(sizeof(FrameHeader) == 28, "Unexpected frame header layout");
static_assert(sizeof(Joint) == 32, "Unexpected joint layout");
static_assert(sizeof(Body) == 1028, "Unexpected body layout");
}  // namespace body_stream
