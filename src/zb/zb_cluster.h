#pragma once

#include "zb_api.h"

af_simple_descriptor_t *zb_cluster_init(u8 initialPosition);
void zb_cluster_poll(void);
bool zb_cluster_is_identifying(void);
void zb_cluster_send_identify(void);
void zb_cluster_set_position(u8 position);
void zb_cluster_report_position(void);
bool zb_cluster_report_battery(u16 millivolts);
