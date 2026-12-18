/* (PC test builds) net.h: the network is up at a made-up address */
#include "net/net.h"
void net_start(void) {}
NetState net_state(void) { return NET_UP; }
const char *net_gateway(void) { return "192.168.1.1"; }
const char *net_ip(void) { return "192.168.1.42"; }
const char *net_message(void) { return ""; }
