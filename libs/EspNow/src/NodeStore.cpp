#include "NodeStore.h"


int8_t NodeStore::getNodeIndex(const NodeAddr addr) {
  if (addr == nullptr) {
    return -1;
  }

  for (uint8_t i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr && memcmp(nodes[i]->macAddress, addr, MAC_ADDR_LEN) == 0) {
      return static_cast<int8_t>(i);
    }
  }

  return -1;
}

void NodeStore::loadNodes() {
  prefs.begin(this->store_ns.c_str());

  for (int i = 0; i < MAX_NODES; i++) {
    String id = String("slot_" + String(i));
    INFO("Loading %s... ", id.c_str());

    if (!prefs.isKey(id.c_str())) {
      PRINTF("NOT FOUND \n");
      this->nodes[i] = nullptr;
      continue;
    }

    PRINTF("FOUND ->");
    uint8_t buffer[sizeof(Node)];

    prefs.getBytes(id.c_str(), &buffer, sizeof(Node));

    nodes[i] = new Node();
    memcpy(nodes[i], buffer, sizeof(Node));


    //memcpy(&instance->nodes[i]->macAddress, &buffer, 6);
    //memcpy(&instance->nodes[i]->name, &buffer[6], sizeof(Node) - 6);

    PRINTF("MAC [%02x:%02x:%02x:%02x:%02x:%02x] NAME [%s] ROLE: %d \n",
      nodes[i]->macAddress[0],
      nodes[i]->macAddress[1],
      nodes[i]->macAddress[2],
      nodes[i]->macAddress[3],
      nodes[i]->macAddress[4],
      nodes[i]->macAddress[5],
      nodes[i]->name,
      nodes[i]->role
    );
  }

  prefs.end();
}

void NodeStore::storeNode(uint8_t idx) {
  if (idx > MAX_NODES) {
    ERROR("Node index [%d] out of bounds \n", idx);
    return;
  }

  if (nodes[idx] == nullptr) return;

  prefs.begin(store_ns.c_str(), false);
  prefs.putBytes(String("slot_" + String(i)).c_str(), (uint8_t*)nodes[i], sizeof(Node));
  prefs.end();

  INFO("Node %d persisted in flash.\n", idx);
}

void NodeStore::storeNodes() {
  prefs.begin(store_ns.c_str(), false);

  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr) {
      prefs.putBytes(String("slot_" + String(i)).c_str(), (uint8_t*)nodes[i], sizeof(Node));
    }
  }

  prefs.end();
  INFO("Nodes persisted in flash.\n");
}

NodeStore::NodeStore(String ns) {
  this->store_ns = ns;
  this->loadNodes();
}

NodeStore::NodeStore() {
  this->loadNodes();
}

bool NodeStore::addNode(Node node) {
  int8_t existingIdx = getNodeIndex(node.macAddress);
  if (existingIdx >= 0) {
    INFO("Node already known, updating \n");
    *nodes[existingIdx] = node;
    storeNode(existingIdx);
    return true;
  }

  for (uint8_t i = 0; i < MAX_NODES; i++) {
    if (nodes[i] == nullptr) {
      nodes[i] = new Node(node);
      storeNode(i);
      return true;
    }
  }

  WARN("Node list full, can't add new node \n");
  return false;
}

Node* NodeStore::getNodeAtSlot(uint8_t idx) {
  if (idx > MAX_NODES) {
    WARN("Slot [%d ]out of bounds getting node \n", idx);
    return nullptr;
  }

  return nodes[idx];
}

Node* NodeStore::getNodeByMac(NodeAddr addr) {
  int8_t idx = getNodeIndex(addr);
  if (idx < 0) {
    return nullptr;
  }

  return nodes[idx];
}

bool NodeStore::removeNode(NodeAddr addr) {
  int8_t idx = getNodeIndex(addr);

  if (idx < 0) {
    return false;
  }

  delete nodes[idx];
  nodes[idx] = nullptr;
  return true;
}
