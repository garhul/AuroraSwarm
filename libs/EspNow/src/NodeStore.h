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
  uint8_t getNodeIndex(NodeAddr addr);
  void loadNodes();
  void storeNodes();
  void listNodes();


  public:
  NodeStore(String storeNamespace);

  bool addNode(Node node);
  Node* getNodeAtSlot(uint8_t slot);
  Node* getNodeByMac(NodeAddr addr);
  bool removeNode(NodeAddr addr);

};
