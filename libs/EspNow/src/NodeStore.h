#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include "types.h"
#include "Logger.h"

#define MAX_NODES 16

class NodeStore {
  private:
  Node* nodes[MAX_NODES] = {};
  Preferences prefs;
  String store_ns = "ns_node_store";

  void listNodes();
  void loadNodes();
  void storeNodes();
  void storeNode(uint8_t idx);


  public:
  NodeStore(String storeNamespace);
  NodeStore() = default;

  bool addNode(Node node);
  Node* getNodeAtSlot(uint8_t slot);
  Node* getNodeByMac(NodeAddr addr);
  int8_t getNodeIndex(const NodeAddr addr);
  bool removeNode(NodeAddr addr);

};
