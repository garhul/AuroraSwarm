#pragma once
#include <Arduino.h>

#define MAX_PAYLOAD_SIZE 128
#define NODE_NAME_LEN 32
#define STATE_PAYLOAD_SIZE 64
#define CMD_PAYLOAD_SIZE 64
#define MAC_ADDR_LEN 6
#define PAIR_KEY_LEN 4

enum class MSG_TYPE : uint8_t {
  MSG_PAIR_REQUEST,   // message to request pairing - broadcast from node
  MSG_PAIR_OK,        // message to accept pairing returned to pairing request from broker - > node
  MSG_STATE_UPDATE,   // message emitted by node on state update node -> broker 
  MSG_NODE_CMD,       // command to node (origin can be a broker or other node)
  MSG_NODE_ST,        // request state update from node, broker -> node
  MSG_TYPE_COUNT
};

enum class NodeRole :uint8_t {
  BROKER,
  AURORA_NODE,
  SENSOR_NODE,
  CONTROL_NODE,
  GENERIC_NODE
};

enum class PAYLOAD_TYPE {
  PAYLOAD_PAIR_REQUEST,
  PAYLOAD_PAIR_OK,
  PAYLOAD_STATE_UPDATE,
  PAYLOAD_NODE_CMD,
  PAYLOAD_NODE_ST
};

enum class AURORA_COMMANDS : uint8_t {
  CMD_PLAY,
  CMD_OFF,
  CMD_PAUSE,
  CMD_PAUSE_RESUME,
  CMD_FX,
  CMD_FX_NEXT,
  CMD_FX_PREV,
  CMD_FX_SPEED,
  CMD_SET_BR,
  CMD_SET_HSV,
  CMD_SET_PX,
  COMMANDS_COUNT
};

typedef uint8_t PairingKey[PAIR_KEY_LEN];
typedef uint8_t NodeAddr[MAC_ADDR_LEN];
typedef uint16_t MessageId;

struct MessageHead {
  MessageId message_id;
  NodeAddr origin;
  NodeAddr dest;
};

template <typename T>
struct Message {
  MessageHead head;
  T body;
};


typedef struct {
  uint8_t msgType = static_cast<uint8_t>(MSG_TYPE::MSG_PAIR_REQUEST);
  PairingKey pairKey;
  char nodeName[NODE_NAME_LEN];
} PairRequestPayload;

typedef struct {
  uint8_t msgType = static_cast<uint8_t>(MSG_TYPE::MSG_NODE_CMD);
  uint8_t data[CMD_PAYLOAD_SIZE] = { 0 };
} CommandPayload;

typedef struct {
  uint8_t msgType = static_cast<uint8_t>(MSG_TYPE::MSG_PAIR_OK);
  uint8_t data[32] = { 0 };
} PairOkPayload;

// 32+6 bytes for a node
typedef struct {
  NodeAddr macAddress;
  NodeRole role;
  uint8_t name[NODE_NAME_LEN];

} Node;

// TODO -> Not implemented yet, to be resolved later
typedef struct {
  uint8_t inBoundAddr[MAC_ADDR_LEN];
  uint8_t outBoundAddr[MAC_ADDR_LEN];
} RoutingRule;

// TODO -> Not implemented yet, to be resolved later
typedef struct {
  uint8_t msgType = static_cast<uint8_t>(MSG_TYPE::MSG_STATE_UPDATE);
  uint8_t payloadType;
  uint8_t body[STATE_PAYLOAD_SIZE];
} StateMessage;
