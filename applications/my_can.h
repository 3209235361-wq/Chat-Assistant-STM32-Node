#ifndef __MY_CAN_H__
#define __MY_CAN_H__
#include "rtdevice.h"
#include <stdbool.h>

#define DEVICES_NUMBER 2
enum device_index{  
    MOTOR_NUMBER_T,
    LED_NUMBER_T,
};

#define MOTOR_ID 0x100
#define LED_ID 0x101

#define IDENTICAL_ACK_ID 0x200
#define MOTOR_ACK 0x20
#define LED_ACK 0x21

#define GEAR_NUMBER 4
#define GEAR_MAX 255
#define GEAR_DEFAULT 200
#define GEAR_MIDDLE 128
#define GEAR_CLOSE 0
extern int devices_gear[GEAR_NUMBER];

typedef struct device_info{
    int device_number;
    rt_uint32_t id;
}device_info_t;
extern device_info_t devices_info[DEVICES_NUMBER];

typedef struct info_use{
    int gear;
    int device_number;
}info_use_t;

typedef struct ack_info{
    uint32_t ack_id;
    uint8_t ack;
    uint8_t device_number;
    char *device_name;
}Ack_Info;
extern Ack_Info ack_info[DEVICES_NUMBER];



bool my_can_match(device_info_t *info, struct rt_can_msg *msg);
void my_can_init(void);
bool my_can_transmit(struct rt_can_msg *msg);
bool my_can_transmit_ack(uint8_t ack,uint8_t device_number);

/*
 * timeout_ms = 0          非阻塞，FIFO 没帧立即返回 false
 * timeout_ms > 0          最多等 timeout_ms 毫秒
 * RT_WAITING_FOREVER      一直阻塞到收到帧
 */
bool my_can_receive(struct rt_can_msg *msg, rt_int32_t timeout_ms);

#endif