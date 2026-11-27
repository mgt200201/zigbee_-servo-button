#pragma once

void servo_init(void);
void servo_request(bool on);
bool servo_busy(void);
bool servo_take_completion(u8 *on);
