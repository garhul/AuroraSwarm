# Mono Repo for Aurora, AuroraSwarm, and related projects


## What is aurora swarm

It is a lightweight network protocol on top of EspNow.
Supporting esp8266, esp32 and esp32-c3 

It works by pairing devices to a central node in a branch,
each central node, referred to as Broker has a list of paired nodes. 
These nodes configure the local branch, a broker can send messages to nodes within it's branch, for this only brokers have a serial interface allowing them to connecting via serial port to another device. 

>NOTE: Enabling wifi and ESPNow is **not supported** ,  there's a **maximum of 16 nodes** per Broker
## Network Branch diagram

```mermaid
mindmap
  root((Broker))
    Node_A
    Node_B
    Node_C
    Broker_B
      Node_X
      Node_Y
      Node_Z
```



There are no roots to a network and a broker can work by relaying messages providing a rough routing interface for messages across branches.


-----
## Device pairing
To make a node join a branch it needs to be paired to a broker,

1. A `pair_request` message is broadcasted by the node containing a preconfigured key, device id, and the device's MAC address
2. A broker capable device receives the `pair_request` message and compares the key provided with its own keyring
3. If request is accepted a `pair_accepted` message is sent back to the initiating node containing the broker MAC address
4. The initating node stores the MAC address of the broker and defines it as its broker
5. The broker stores the Node's MAC address on its lists of known (paired) nodes
6. From now on the paired node will only accept messages from its broker


## Device messaging

1. A broker recevies a command to send a message to a node
2. The broker checks it has the node in its list of known nodes
3. Broker sends the message to the destination node


__To Be Implemented__

- Collision detection


- Message relaying:
  
  Broker recevies a message for a node not in it's list so it sends it to all connected nodes.

  message to node_a -> Broker A -> broker B-> Node_a 

- Bidirectional relaying:
  while inefficient, still useful. A node can respond to a message originating in other branch

  Messages will contain `origin` and `dest` fields for the brokers to redirect them, allowing a node to reply to origin when receiving a message, and brokers would then redirect these messages  

  node_c <-> Broker A <-> broker B <-> Node_a 

- OTA
  Over the air updates with some mechanism to ensure safety

- Web interface for configuration (boot in config mode)


## Broker serial interface
Brokers provide a serial interface to allow a computer or other device to send messages to a node in the Broker's local branch.


## Directory structure
- AuroraNode -> AuroraSwarm (EspNow) LED controller node
- GroundControl -> AuroraSwarm (EspNow) Ground control, broker node

