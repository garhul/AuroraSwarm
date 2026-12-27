#pragma once

#include "types.h"
#include <Arduino.h>
#include "Logger.h"

#ifdef ESP32
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_mac.h> 
#include <esp_now.h>

#elif defined(ESP8266)
#define ESP_OK 0
#include <ESP8266WiFi.h>
#include <espnow.h>
#endif

#include <Preferences.h>

#define MAX_NODES 16 // first peer is broadcast addr
#define ESPNOW_WIFI_CHANNEL 6
#define MAX_PAYLOAD_SIZE 128
#define PAIR_REQ_TTL 2000 // TTL of a pair request in ms
#define AS_BROKER false
#define MAX_KEYS 4

typedef void (*MessageHandler)(uint8_t* macAddr, uint8_t* message, uint8_t len);

class ESPNowWrapper {
  private:
  static ESPNowWrapper* instance;
  Node* nodes[MAX_NODES] = {};
  bool paired;
  MessageHandler handlers[(uint8_t)MSG_TYPE::MSG_TYPE_COUNT];
  bool autoPair;
  bool isBroker;
  Preferences prefs;
  uint64_t pairReqTTL = 0;
  PairingKey allowedPairingKeys[MAX_KEYS] = { 0 };
  NodeAddr macAddr;
  uint16_t msg_id = 0;

  void printMac(const uint8_t* macAddr);
  static void onMessage(uint8_t* macAddr, uint8_t* msg, uint8_t len);
  static void pairRequestHandler(uint8_t* macAddr, uint8_t* onMessage, uint8_t len);
  static void pairOkHandler(uint8_t* macAddr, uint8_t* msg, uint8_t len);
  bool send(const NodeAddr dest, const uint8_t* message, unsigned int len);

  MessageHead buildMessageHead(const NodeAddr dest);

  void loadNodes();
  void storeNodes();
  void addPeer(const uint8_t macAddr[6]);
  bool isPairingKeyAllowed(PairingKey k);
  ESPNowWrapper(bool asBroker);

  public:
  ESPNowWrapper(const ESPNowWrapper& obj) = delete;

  // Static method to get the Singleton instance
  static ESPNowWrapper* getInstance(bool as_broker);
  static ESPNowWrapper* getInstance();


  void begin();
  void requestToPair(PairingKey k);

  void registerHandler(MSG_TYPE id, MessageHandler handler);
  void unregisterHandler(MSG_TYPE id);
  void setAutoPair(bool enable);

  // Node management methods
  void listNodes();

  /** Adds a new node to the list of registered nodes */
  bool addNode(const Node* node, bool asBroker = false);
  bool addNode(uint8_t macAddr[6], uint8_t name[26], bool asBroker = false);

  bool removeNode(const uint8_t macAddr[6]);
  bool removeNode(const uint8_t index);

  bool updateNode(uint8_t index, const Node* node);

  template <typename T>
  bool sendToNode(const Node* node, const T& message);

  template <typename T>
  bool sendToNode(uint8_t index, const T& message);

  template <typename T>
  bool broadcast(const T& body);

  template <typename T>
  void sendToAll(const T& body);

  // allow to add pairing keys
  void addPairingKey(PairingKey k);

  Node* getNode(const uint8_t macAddr[6]);
  int8_t getNodeIndex(const uint8_t macAddr[6]);
  Node** getNode();

  bool isPaired();
};

template <typename T>
void ESPNowWrapper::sendToAll(const T& body) {
  INFO("Sending message to all nodes\n");

  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr) {
      instance->send(nodes[i]->macAddress, reinterpret_cast<const uint8_t*>(&body), sizeof(T));
    }
  }

}

template <typename T>
bool ESPNowWrapper::broadcast(const T& body) {
  NodeAddr bcast = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
  return instance->send(bcast, reinterpret_cast<const uint8_t*>(&body), sizeof(T));
};

template <typename T>
bool ESPNowWrapper::sendToNode(uint8_t nodeIndex, const T& body) {
  if (nodeIndex >= MAX_NODES) {
    ERROR("Slot [%d] is out of bounds \n", nodeIndex);
    return false;
  }

  if (nodes[nodeIndex] == nullptr) {
    ERROR("No node found on index %d\n", nodeIndex);
  }

  return instance->send(nodes[nodeIndex]->macAddress, reinterpret_cast<const uint8_t*>(&body), sizeof(T));
}

template <typename T>
bool ESPNowWrapper::sendToNode(const Node* node, const T& message) {
  return instance->send(node->macAddress,
                        reinterpret_cast<const uint8_t*>(&message), static_cast<uint8_t>(sizeof(T)));
}