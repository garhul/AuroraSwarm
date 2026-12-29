#include "EspNowWrapper.h"
ESPNowWrapper* ESPNowWrapper::instance = nullptr;

#ifdef ESP32
void OnDataSent(const uint8_t* mac_addr, esp_now_send_status_t status) {

  DEBUG("SENT DATA: ");
  debugPrint((uint8_t*)mac_addr, 6);
  DEBUG("STATUS %s \n", String(status).c_str());

}
#endif

ESPNowWrapper* ESPNowWrapper::getInstance(ESPNowWrapperConfig cfg) {
  if (instance == nullptr) {
    new ESPNowWrapper(cfg);
  }

  return instance;
}

ESPNowWrapper::ESPNowWrapper(ESPNowWrapperConfig cfg) {
  instance = this;
  instance->cfg = cfg;

  instance->nodes = NodeStore(cfg.storeNamespace);
}

bool ESPNowWrapper::isPaired() {
  return instance->paired;
}

void ESPNowWrapper::addPeer(const NodeAddr addr) {
#ifdef ESP32

  esp_now_peer_info_t peerInfo;
  memset(&peerInfo, 0, sizeof(peerInfo));
  memcpy(peerInfo.peer_addr, addr, sizeof(NodeAddr));
  peerInfo.channel = instance->cfg.defaultChannel;
  peerInfo.encrypt = false;

  if (esp_now_is_peer_exist(peerInfo.peer_addr)) {
    WARN("Peer already known \n");
  } else  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    ERROR("Failed to add peer \n");
  }

#elif defined(ESP8266)
  esp_now_add_peer((uint8_t*)addr, ESP_NOW_ROLE_COMBO, 1, NULL, 0);
#endif

}

void ESPNowWrapper::begin() {

  if (instance == nullptr) {
    ERROR("no instance!");
    return;
  }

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

  // TODO -> Bind this to a messsage processor

  if (instance->cfg.isBroker) {
    registerHandler(MSG_TYPE::MSG_PAIR_REQUEST, &ESPNowWrapper::pairRequestHandler);
  } else {
    registerHandler(MSG_TYPE::MSG_PAIR_OK, &ESPNowWrapper::pairOkHandler);
  }


  for (uint8_t idx = 0; idx < MAX_NODES; idx++) {
    Node* n = nodes.getNodeAtSlot(idx);
    if (n == nullptr) continue;

    instance->addPeer(n->macAddress);
  }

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

bool ESPNowWrapper::addNode(const Node* node) {
  uint8_t idx = 0;
  INFO(" Adding node: %s \n", node->name);

  if (!instance->nodes.addNode(*node)) {
    ERROR("Unable to add Node, list is full \n");
    return false;
  }

  INFO("Adding new Peer [%02x:%02x:%02x:%02x:%02x:%02x]\n",
    node->macAddress[0],
    node->macAddress[1],
    node->macAddress[2],
    node->macAddress[3],
    node->macAddress[4],
    node->macAddress[5]
  );

  instance->addPeer(node->macAddress);
  return true;
}

bool ESPNowWrapper::removeNode(const NodeAddr addr) {

  int8_t idx = instance->nodes.getNodeIndex(addr);

  if (idx < 0) {
    ERROR("Node not found \n");
    return false;
  }

  return instance->removeNode(idx);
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


// System message handlers
// Pairing, system update, etc

// TODO -> make this a queue managed message in a message handler 
void ESPNowWrapper::pairRequestHandler(uint8_t* macAddr, uint8_t* message, uint8_t len) {
  INFO("Pairing request received size[%d] \n", len);
  DEBUG("Payload: addr[%02x:%02x:%02x:%02x:%02x:%02x] \n", macAddr[0], macAddr[1], macAddr[2], macAddr[3], macAddr[4], macAddr[5]);

  if (!instance->cfg.autopair) {
    WARN("Request rejected, autopairing is disabled \n");
    return;
  }

  PairRequestPayload payload{};
  memcpy(&payload, message, len);
  payload.nodeName[sizeof(payload.nodeName) - 1] = '\0';
  DEBUG("  Payload: name[%s] \n", payload.nodeName);
  DEBUG("  Payload: key[%02x:%02x:%02x:%02x] \n", payload.pairKey[0], payload.pairKey[1], payload.pairKey[2], payload.pairKey[3]);

  if (!instance->isPairingKeyAllowed(payload.pairKey)) {
    WARN("Pairing key not allowed \n");
    return;
  }

  // This needs to be changed (Pair request requires node info to be sent)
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



// Turn this into a queued message, to be serviced when possible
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




void ESPNowWrapper::requestToPair(PairingKey k) {
  pairReqTTL = millis() + PAIR_REQ_TTL;
  PairRequestPayload p;

  String nodeName = String(__BASE_NAME__);
  memcpy(&p.pairKey, k, sizeof(PairingKey));
  nodeName.toCharArray(p.nodeName, NODE_NAME_LEN);

  instance->broadcast<PairRequestPayload>(p);
}



// ------------------------- CUT BEFORE THIS LINE ------------------------- //

// EVERYTHING HERE BELONGS TO SOME PURPOSE_SPECIFIC COMPONENT


// Pairing keys should be managed via web ui / terminal into a keyring and that keyring should be passed to the wrapper on init 
void ESPNowWrapper::addPairingKey(PairingKey k) {
  static uint8_t keyIndex = 0;

  memcpy(instance->allowedPairingKeys + (keyIndex * sizeof(PairingKey)), k, sizeof(PairingKey));
  keyIndex++;
}

// TODO -> Move to prefs & keyring
bool ESPNowWrapper::isPairingKeyAllowed(PairingKey k) {
  for (uint8_t idx = 0; idx < MAX_KEYS; idx++) {
    debugPrint(k, 4);
    debugPrint(instance->allowedPairingKeys[idx], 4);

    if (memcmp(instance->allowedPairingKeys[idx], k, sizeof(PairingKey)) == 0) return true;
  }

  return false;
}


// This message needs to be handled by the transport layer when processing a queue message on the outbound queue
MessageHead ESPNowWrapper::buildMessageHead(const NodeAddr dest) {
    // Construct message head
  MessageHead msgHead{};
  msgHead.message_id = ++instance->msg_id;
  memcpy(&msgHead.origin, instance->macAddr, sizeof(NodeAddr));
  memcpy(&msgHead.dest, dest, sizeof(NodeAddr));

  return msgHead;
}

// logic here belongs to the terminal, in any case we should expose access to the node store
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



// This logic belongs to a message processor / handler which will take something from the queue and handle it
void ESPNowWrapper::registerHandler(MSG_TYPE id, MessageHandler handler) {
  this->handlers[(uint8_t)id] = handler;
}