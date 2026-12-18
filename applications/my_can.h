#ifndef __MY_CAN_H__
#define __MY_CAN_H__
#include "rtdevice.h"
#include <stdbool.h>

/* receive message format */
// identifier: DEVICE_ID
// data_length_code: 2
// data: <device_number>, <value>

/* transmit message format */
// identifier: IDENTICAL_ACK_ID
// data_length_code: 3
// data: <ack>, <device_number>, <gear>

/* state return message format */
// identifier: STATE_RETURN_ID
// data_length_code: 3
// data: <device0:gear>, <device1:gear>, <reserved:0>

/* heartbeat frame format */
// indentifier: HEARTBEAT_ID
// data_length_code: 1
// data: <seq>

#define DEVICES_NUMBER 2
enum device_index{  
    MOTOR_NUMBER_T,
    LED_NUMBER_T,
};

/* device ID*/
#define MOTOR_ID 0x100
#define LED_ID 0x101

/* ack frame ID  and value */
#define IDENTICAL_ACK_ID 0x200
#define MOTOR_ACK 0x20
#define LED_ACK 0x21

/* state return frame ID */
#define STATE_RETURN_ID 0x180

/* heartbeat frame ID */
#define HEARTBEAT_ID 0x181

#define GEAR_NUMBER 4
#define GEAR_MAX 255
#define GEAR_DEFAULT 200
#define GEAR_MIDDLE 128
#define GEAR_CLOSE 0

typedef struct device_info{
    int device_number;
    rt_uint32_t id;
}device_info_t;
extern const device_info_t devices_info[DEVICES_NUMBER];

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
extern const Ack_Info ack_info[DEVICES_NUMBER];

bool my_can_match(struct rt_can_msg *msg);
void my_can_init(void);
bool my_can_transmit(struct rt_can_msg *msg);
bool my_can_transmit_ack(info_use_t *info_use);
bool my_can_transmit_state_return(int gear0, int gear1);

/*
 * timeout_ms = 0          非阻塞，FIFO 没帧立即返回 false
 * timeout_ms > 0          最多等 timeout_ms 毫秒
 * RT_WAITING_FOREVER      一直阻塞到收到帧
 */
bool my_can_receive(struct rt_can_msg *msg, rt_int32_t timeout_ms);

#endif