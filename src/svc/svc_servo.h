#pragma once

void svc_servo_init(void);
void svc_servo_restore(void);
u8 svc_servo_angle(bool on);
bool svc_servo_set_angles(u8 off, u8 on);
bool svc_servo_request(bool on);
bool svc_servo_target(void);
bool svc_servo_busy(void);
bool svc_servo_poll(void);
u8 svc_servo_position(void);
