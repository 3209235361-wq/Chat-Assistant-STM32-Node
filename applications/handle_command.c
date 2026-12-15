#include "handle_command.h"
#include "Motor.h"
#include "led.h"

static rt_err_t Motor_set(int value);
static rt_err_t led_set(int value);
extern struct rt_semaphore can_semaphore;


static table_t table[DEVICES_NUMBER]={
    {.device_number=MOTOR_NUMBER,.device_name=MOTOR_NAME,.func=Motor_set},
    {.device_number=LED_NUMBER,.device_name=LED_NAME,.func=led_set},
};

rt_err_t handle_command(info_use_t *info_use){
    for(int i=0;i<DEVICES_NUMBER;i++){
        if(table[i].device_number==info_use->device_number){
            return (table[i].func(info_use->gear));
        }
    }
    return -RT_ERROR;
}

static rt_err_t Motor_set(int value){
    if(value<0 || value>255){
        rt_kprintf("Motor_set: value out of range\n");
        return -RT_ERROR;
    }
    Motor_set_speed(value);
    rt_sem_release(&can_semaphore);
    return RT_EOK;
}
static rt_err_t led_set(int value){
    if(value<0 || value>255){
        rt_kprintf("led_set: value out of range\n");
        return -RT_ERROR;
    }
    led_set_brightness(value);
    rt_sem_release(&can_semaphore);
    return RT_EOK;
}