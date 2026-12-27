#include "EspNowWrapper.h"
ESPNowWrapper* ESPNowWrapper::instance = nullptr;

inline void debugPrint(uint8_t* data, size_t len) {
#ifndef __DEBUG__
  return;
#endif

  DEBUG("Data (%d bytes): ", len);

  for (size_t i = 0; i < len; i++) {
    PRINTF("%02x ", data[i]);
  }
  PRINTF("\n");
};

/** Iterates through all nodes in the list and prints out the macAddress value */
// void listAllnodes(Node* d[MAX_NODES]) {
//   INFO("Listing all nodes:");
//   for (int i = 0; i < MAX_NODES; i++) {
//     if (d[i] != nullptr) {
//      PRINTF("  Node %d: [%02x:%02x:%02x:%02x:%02x:%02x]\n",
//         i,
//         d[i]->macAddress[0], d[i]->macAddress[1], d[i]->macAddress[2],
//         d[i]->macAddress[3], d[i]->macAddress[4], d[i]->macAddress[5]);
//     }
//   }
// }

#ifdef ESP32
void OnDataSent(const uint8_t* mac_addr, esp_now_send_status_t status) {

  DEBUG("SENT DATA: ");
  debugPrint((uint8_t*)mac_addr, 6);
  DEBUG("STATUS %s \n", String(status).c_str());

}
#endif

ESPNowWrapper* ESPNowWrapper::getInstance(bool as_broker = AS_BROKER) {
  if (instance == nullptr) {
    new ESPNowWrapper(as_broker);
  }

  return instance;
}

ESPNowWrapper* ESPNowWrapper::getInstance() {
  if (instance == nullptr) {
    new ESPNowWrapper(AS_BROKER);
  }

  return instance;
}

bool ESPNowWrapper::isPairingKeyAllowed(PairingKey k) {
  for (uint8_t idx = 0; idx < MAX_KEYS; idx++) {
    debugPrint(k, 4);
    debugPrint(instance->allowedPairingKeys[idx], 4);

    if (memcmp(instance->allowedPairingKeys[idx], k, sizeof(PairingKey)) == 0) return true;
  }

  return false;
}

ESPNowWrapper::ESPNowWrapper(bool isBroker) {
  instance = this;
  instance->isBroker = isBroker;
}

void ESPNowWrapper::pairRequestHandler(uint8_t* macAddr, uint8_t* message, uint8_t len) {
  INFO("Pairing request received size[%d] \n", len);
  PRINTF("  Payload: addr[%02x:%02x:%02x:%02x:%02x:%02x] \n", macAddr[0], macAddr[1], macAddr[2], macAddr[3], macAddr[4], macAddr[5]);

  if (!instance->autoPair) {
    PRINTF("Request rejected, autopairing is disabled \n");
    return;
  }

  PairRequestPayload payload{};
  memcpy(&payload, message, len);
  payload.nodeName[sizeof(payload.nodeName) - 1] = '\0';
  PRINTF("  Payload: name[%s] \n", payload.nodeName);
  PRINTF("  Payload: key[%02x:%02x:%02x:%02x] \n", payload.pairKey[0], payload.pairKey[1], payload.pairKey[2], payload.pairKey[3]);


  if (!instance->isPairingKeyAllowed(payload.pairKey)) {
    WARN("Pairing key not allowed \n");
    return;
  }

  Node* d = new Node();
  memcpy(d->macAddress, macAddr, 6);
  memcpy(d->name, payload.nodeName, sizeof(d->name));
  d->name[sizeof(d->name) - 1] = '\0';

  if (!instance->addNode(d)) {
    ERROR("Error adding node \n");
    return;
  };

  PairOkPayload reqOk;
  strncpy((char*)&reqOk.data, "OK", 3);

  instance->sendToNode(d, reqOk);
}

void ESPNowWrapper::registerHandler(MSG_TYPE id, MessageHandler handler) {
  this->handlers[(uint8_t)id] = handler;
}

void ESPNowWrapper::pairOkHandler(uint8_t* macAddr, uint8_t* msg, uint8_t len) {
  INFO("Pairing OK received");
  PRINTF("  From: [%02x:%02x:%02x:%02x:%02x:%02x] \n", macAddr[0], macAddr[1], macAddr[2], macAddr[3], macAddr[4], macAddr[5]);

  if (instance->pairReqTTL < millis()) {
    PRINTF("Request rejected, pairing window expired\n");
    return;
  }

  INFO("Adding broker \n");

  Node* broker = new Node();
  memcpy(broker->macAddress, macAddr, 6);
  memcpy(broker->name, "Broker", 7);
  instance->addNode(broker, true);
  instance->paired = true;
}

void ESPNowWrapper::addPeer(const uint8_t macAddr[6]) {
#ifdef ESP32

  esp_now_peer_info_t peerInfo;
  memset(&peerInfo, 0, sizeof(peerInfo));
  memcpy(peerInfo.peer_addr, macAddr, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_is_peer_exist(peerInfo.peer_addr)) {
    WARN("Peer already known \n");
  } else  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    ERROR("Failed to add peer \n");
  }

#elif defined(ESP8266)
  esp_now_add_peer((uint8_t*)macAddr, ESP_NOW_ROLE_COMBO, 1, NULL, 0);
#endif

}

bool ESPNowWrapper::isPaired() {
  return instance->paired;
}

void ESPNowWrapper::begin() {
  INFO("broker: %d \n", instance->isBroker);
  if (instance == nullptr) {
    ERROR("no instance!");
    return;
  }

  instance->prefs.begin("broker_prefs", false);
  uint32_t boot = instance->prefs.getUInt("boot", 0);
  boot++;
  instance->prefs.putUInt("boot", boot);
  instance->prefs.end();

  INFO(" Boot count: %d\n", boot);
  instance->paired = false;
  autoPair = false;
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    PRINTF("Error initializing ESP-NOW");
    return;
  }


#ifdef ESP32
  WiFi.enableLongRange(true);
  INFO("TX POWER: %d \n", WiFi.getTxPower());
  esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_LORA_250K);
#endif

  INFO("ESP-NOW initialized\n");
  uint8_t broadcastAddress[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
  addPeer(broadcastAddress);

  INFO("Broadcast peer added\n");

#ifdef ESP8266 
  WiFi.printDiag(Serial);
#endif

#ifdef ESP32
  esp_err_t ret = esp_wifi_get_mac(WIFI_IF_STA, instance->macAddr);

  if (ret == ESP_OK) {
    INFO(" Node Name %s\n", __BASE_NAME__);
    INFO(" MAC Address: [%02x:%02x:%02x:%02x:%02x:%02x]\n",
                  instance->macAddr[0], instance->macAddr[1], instance->macAddr[2],
                  instance->macAddr[3], instance->macAddr[4], instance->macAddr[5]);
  } else {
    ERROR("Failed to read MAC address \n");
  }

#elif defined(ESP8266)
  INFO(" local mac: %s \n", String(WiFi.macAddress()).c_str());
  WiFi.macAddress().toCharArray((char*)instance->macAddr, MAC_ADDR_LEN);
#endif

  INFO(" Wi-Fi Channel: %d\n", WiFi.channel());

#ifdef ESP32
  esp_now_register_send_cb(esp_now_send_cb_t(OnDataSent));
  esp_now_register_recv_cb((esp_now_recv_cb_t)&ESPNowWrapper::onMessage);
#elif defined(ESP8266)
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(&ESPNowWrapper::onMessage);
#endif

  if (!isBroker) {
    registerHandler(MSG_TYPE::MSG_PAIR_OK, &ESPNowWrapper::pairOkHandler);
  } else {
    registerHandler(MSG_TYPE::MSG_PAIR_REQUEST, &ESPNowWrapper::pairRequestHandler);
  }

  loadNodes();

}

void ESPNowWrapper::onMessage(uint8_t* macAddr, uint8_t* msg, uint8_t len) {
  DEBUG("Received message \n");
  debugPrint(msg, len);

  // Rebuild message head
  MessageHead msgHead = { 0 };
  memcpy(&msgHead.message_id, msg, sizeof(MessageId));
  memcpy(msgHead.origin, msg + 2, sizeof(NodeAddr));
  memcpy(msgHead.dest, msg + sizeof(MessageId) + sizeof(NodeAddr), sizeof(NodeAddr));

  MSG_TYPE messageType = (MSG_TYPE)msg[sizeof(MessageHead)];

  // if relay was enabled we would just relay this message if we're not the destinatary for it.

  INFO("Message type [%02x] \n", messageType);

  bool do_relay = false;
  if (
    (memcmp(msgHead.dest, instance->macAddr, 6) != 0) &&
    messageType != MSG_TYPE::MSG_PAIR_REQUEST) {
    INFO("Message dest [%02x:%02x:%02x:%02x:%02x:%02x] is not current node [%02x:%02x:%02x:%02x:%02x:%02x] \n",
      msgHead.dest[0],
      msgHead.dest[1],
      msgHead.dest[2],
      msgHead.dest[3],
      msgHead.dest[4],
      msgHead.dest[5],
      instance->macAddr[0],
      instance->macAddr[1],
      instance->macAddr[2],
      instance->macAddr[3],
      instance->macAddr[4],
      instance->macAddr[5]
    );

    if (do_relay) {
      // TODO -> Implement message relaying
      INFO("Relaying message \n");
    }
    return;
  }

  bool oversized = false;
  uint8_t payloadLen = len - sizeof(MessageHead);
  switch (messageType) {
    case MSG_TYPE::MSG_PAIR_REQUEST:
      if (!instance->isBroker) {
        INFO("Ignoring pair request, not a broker\n");
        return;
      }
      oversized = (payloadLen > sizeof(PairRequestPayload));
      break;

    case MSG_TYPE::MSG_PAIR_OK:
      oversized = (payloadLen > sizeof(PairOkPayload));
      break;

    case MSG_TYPE::MSG_STATE_UPDATE:
      oversized = (payloadLen > sizeof(StateMessage));
      break;
  }

  if (oversized) {
    WARN("Msg body size too long, dropping \n");
    return;
  }

  if (instance->handlers[(uint8_t)messageType] == nullptr) {
    WARN("No handler registered for msgType: %d \n", messageType);
    return;
  }

  if (messageType != MSG_TYPE::MSG_PAIR_REQUEST && messageType != MSG_TYPE::MSG_PAIR_OK && instance->getNode(macAddr) == nullptr) {
    WARN("Ignoring message from unknown peer [%02x:", macAddr[0]);
    PRINTF("%02x:", macAddr[1]);
    PRINTF("%02x:", macAddr[2]);
    PRINTF("%02x:", macAddr[3]);
    PRINTF("%02x:", macAddr[4]);
    PRINTF("%02x]\n", macAddr[5]);
    return;
  }

  // handle over only the payload part
  instance->handlers[(uint8_t)messageType](macAddr, msg + sizeof(MessageHead), len - sizeof(MessageHead));
}

bool ESPNowWrapper::addNode(const Node* node, bool asBroker) {
  uint8_t idx = 0;
  INFO(" Adding node: %s \n", node->name);

  if (!asBroker) {
    if (getNode(node->macAddress) != nullptr) {
      INFO("Node already registered \n");
      idx = getNodeIndex(node->macAddress);
      // return true;
    } else {

    // Add the node to the list, node position 0 is reserved for broker
      for (int i = 1; i < MAX_NODES; i++) {
        if (instance->nodes[i] == nullptr) {
          idx = i;
          break;
        }
      }

      if (idx == 0) {
        ERROR("Unable to add Node, list is full \n");
        return false;
      }
    }
    INFO("Adding new Peer [%02x:%02x:%02x:%02x:%02x:%02x]\n",
        node->macAddress[0],
        node->macAddress[1],
        node->macAddress[2],
        node->macAddress[3],
        node->macAddress[4],
        node->macAddress[5]
    );
  } else {
    INFO(" Adding new Broker [%02x:%02x:%02x:%02x:%02x:%02x]\n",
          node->macAddress[0],
          node->macAddress[1],
          node->macAddress[2],
          node->macAddress[3],
          node->macAddress[4],
          node->macAddress[5]
    );
  }

  if (instance->nodes[idx] != nullptr) {
    delete instance->nodes[idx];
  }

  instance->nodes[idx] = (Node*)node;

  instance->prefs.begin("nodes", false);
  String key = String("slot_" + String(idx)).c_str();
  DEBUG("storing under key %s \n", key.c_str());
  instance->prefs.putBytes(key.c_str(), (uint8_t*)node, sizeof(Node));
  instance->prefs.end();

  instance->addPeer(node->macAddress);
  return true;
}

bool ESPNowWrapper::removeNode(const uint8_t macAddres[6]) {
  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr && memcmp(instance->nodes[i]->macAddress, macAddres, 6) == 0) {
      return instance->removeNode(i);
    }
  }
  ERROR("Node not found \n");
  return false;
}

bool ESPNowWrapper::removeNode(uint8_t idx) {

  if (idx >= MAX_NODES) {
    ERROR("Index[%d] out of bounds trying to remove node \n", idx);
  }

  if (instance->nodes[idx] != nullptr) {
    if (esp_now_del_peer((uint8_t*)(nodes[idx]->macAddress)) != ESP_OK) {
      WARN("Failed to unregister peer [%02x:%02x:%02x:%02x:%02x:%02x], may not be registered\n",
        nodes[idx]->macAddress[0], nodes[idx]->macAddress[1], nodes[idx]->macAddress[2],
        nodes[idx]->macAddress[3], nodes[idx]->macAddress[4], nodes[idx]->macAddress[5]);
    }

    instance->prefs.begin("nodes", false);
    if (!instance->prefs.remove(String("slot_" + String(idx)).c_str())) {
      ERROR("Error deleting node key from flash ram \n");
      instance->prefs.end();
      return false;
    };

    instance->prefs.end();
    delete nodes[idx];
    nodes[idx] = nullptr;
    INFO(" Node removed and preferences updated.\n");
    return true;
  }

  ERROR("Failed to remove peer [%02x:%02x:%02x:%02x:%02x:%02x] NOT FOUND \n",
          nodes[idx]->macAddress[0], nodes[idx]->macAddress[1], nodes[idx]->macAddress[2],
          nodes[idx]->macAddress[3], nodes[idx]->macAddress[4], nodes[idx]->macAddress[5]);
  return false;
}

void ESPNowWrapper::storeNodes() {
  instance->prefs.begin("nodes", false);

  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr) {
      instance->prefs.putBytes(String("slot_" + String(i)).c_str(), (uint8_t*)nodes[i], sizeof(Node));
    }
  }

  instance->prefs.end();
  INFO("Nodes stored in flash.\n");
}

void ESPNowWrapper::listNodes() {
  for (int i = 0; i < MAX_NODES; i++) {
    if (instance->nodes[i] == nullptr) {
      continue;
    }
    INFO("[ NODE ] - SLOT %d - MAC [%02x:%02x:%02x:%02x:%02x:%02x] ",
            i,
           nodes[i]->macAddress[0], nodes[i]->macAddress[1], nodes[i]->macAddress[2],
           nodes[i]->macAddress[3], nodes[i]->macAddress[4], nodes[i]->macAddress[5]);
    INFO("  NAME [%s]\n", nodes[i]->name);
  }
}

void ESPNowWrapper::loadNodes() {
  instance->prefs.begin("nodes", false);

  for (int i = 0; i < MAX_NODES; i++) {
    String id = String("slot_" + String(i));
    INFO("Loading %s... ", id.c_str());

    if (!instance->prefs.isKey(id.c_str())) {
      PRINTF("NOT FOUND \n");
      instance->nodes[i] = nullptr;
      continue;
    }

    PRINTF("FOUND ->");

    uint8_t buffer[sizeof(Node)];

    // Node* node;
    instance->prefs.getBytes(id.c_str(), &buffer, sizeof(Node));

    instance->nodes[i] = new Node();
    memcpy(&instance->nodes[i]->macAddress, &buffer, 6);
    memcpy(&instance->nodes[i]->name, &buffer[6], sizeof(Node) - 6);

    PRINTF("MAC [%02x:", nodes[i]->macAddress[0]);
    PRINTF("%02x:", nodes[i]->macAddress[1]);
    PRINTF("%02x:", nodes[i]->macAddress[2]);
    PRINTF("%02x:", nodes[i]->macAddress[3]);
    PRINTF("%02x:", nodes[i]->macAddress[4]);
    PRINTF("%02x]", nodes[i]->macAddress[5]);
    PRINTF("  NAME [%s]\n", nodes[i]->name);

    instance->addPeer(nodes[i]->macAddress);
    if (i == 0) {
      instance->paired = true;
    }
  }

  instance->prefs.end();
}

Node* ESPNowWrapper::getNode(const uint8_t macAddr[6]) {
  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr && memcmp(instance->nodes[i]->macAddress, macAddr, 6) == 0) {
      return instance->nodes[i];
    }
  }
  return nullptr;
};

int8_t ESPNowWrapper::getNodeIndex(const uint8_t macAddr[6]) {
  for (int i = 0; i < MAX_NODES; i++) {
    if (nodes[i] != nullptr && memcmp(instance->nodes[i]->macAddress, macAddr, 6) == 0) {
      return i;
    }
  }
  return -1;
};

Node** ESPNowWrapper::getNode() {
  return nodes;
}

MessageHead ESPNowWrapper::buildMessageHead(const NodeAddr dest) {
    // Construct message head
  MessageHead msgHead{};
  msgHead.message_id = ++instance->msg_id;
  memcpy(&msgHead.origin, instance->macAddr, sizeof(NodeAddr));
  memcpy(&msgHead.dest, dest, sizeof(NodeAddr));

  return msgHead;
}

bool ESPNowWrapper::send(const NodeAddr dest, const uint8_t* body, unsigned int len) {
  // TODO -> implement retries with incremental backoff
  INFO(" Sending message to [%02x:%02x:%02x:%02x:%02x:%02x] \n",
    dest[0],
    dest[1],
    dest[2],
    dest[3],
    dest[4],
    dest[5]
  );

  if (!esp_now_is_peer_exist((uint8_t*)dest)) {
    ERROR("peer doesn't exist \n");
  }

  if (len > MAX_PAYLOAD_SIZE) {
    ERROR("Error sending message, message larger than max buffer size of %d bytes\n", MAX_PAYLOAD_SIZE);
    return false;
  }

  uint8_t buffSize = sizeof(MessageHead) + len;
  uint8_t sendBuff[buffSize] = { 0 };

  MessageHead h = buildMessageHead(dest);

  DEBUG("buffziese %d \n", buffSize);

  memcpy(sendBuff, &h, sizeof(MessageHead));
  memcpy(sendBuff + sizeof(MessageHead), body, len);

  int result = esp_now_send((uint8_t*)dest, (uint8_t*)&sendBuff, buffSize);

  if (result == ESP_OK) {
    INFO("Message sent successfully\n");
    return true;
  } else {
    ERROR("Error sending message %d\n", result);
    return false;
  }

}

void ESPNowWrapper::setAutoPair(bool enable) {
  autoPair = enable;
}

void ESPNowWrapper::addPairingKey(PairingKey k) {
  static uint8_t keyIndex = 0;

  memcpy(instance->allowedPairingKeys + (keyIndex * sizeof(PairingKey)), k, sizeof(PairingKey));
  keyIndex++;
}

void ESPNowWrapper::requestToPair(PairingKey k) {
  pairReqTTL = millis() + PAIR_REQ_TTL;
  PairRequestPayload p;

  String nodeName = String(__BASE_NAME__);
  memcpy(&p.pairKey, k, sizeof(PairingKey));
  nodeName.toCharArray(p.nodeName, NODE_NAME_LEN);

  instance->broadcast<PairRequestPayload>(p);
}

