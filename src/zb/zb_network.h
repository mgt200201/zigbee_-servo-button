#pragma once

#include "zb_api.h"

typedef enum {
    ZB_NETWORK_IDLE,
    ZB_NETWORK_COMMISSIONING,
    ZB_NETWORK_REJOINING,
    ZB_NETWORK_RESETTING,
} zb_network_state_t;

void zb_network_stack_init(void);
void zb_network_start(af_simple_descriptor_t *endpoint);
void zb_network_fast_poll(void);
void zb_network_request_join(void);
void zb_network_factory_reset(void);
zb_network_state_t zb_network_state(void);
bool zb_network_is_resetting(void);
bool zb_network_ota_active(void);
bool zb_network_keeps_awake(void);
