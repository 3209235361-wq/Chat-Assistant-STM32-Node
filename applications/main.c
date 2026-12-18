/*
 编译	Ctrl+Shift+B（默认 build 任务）
 调试	F5 → "OpenOCD Debug (ST-Link)"（会先自动 build）
 清理 / 重编译	Ctrl+Shift+P → Run Task → clean / rebuild
 烧录	Run Task → flash（先 build，再 OpenOCD 烧写并校验复位）
 串口	UART1，PA9(TX) / PA10(RX)，115200
 */

#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#include "Motor.h"
#include "led.h"
#include "my_can.h"
#include "handle_command.h"

#define DBG_TAG "main"
#define DBG_LVL DBG_LOG
#include <rtdbg.h>

info_use_t info_use={0};

struct rt_semaphore can_semaphore;
static rt_mq_t can_mq = RT_NULL;
struct rt_can_msg msg={0};

bool alive=true;
volatile rt_tick_t last_time_tick=0;

static void can_Task(void *parameters){
    last_time_tick=rt_tick_get();
    while(1){
        /* 阻塞等待：收到一帧才返回，没帧时线程挂起不占 CPU */
        if(my_can_receive(&msg, RT_WAITING_FOREVER)){
            last_time_tick=rt_tick_get();
            bool match = my_can_match(&msg);
            if(match){
                info_use.gear = msg.data[1];
                info_use.device_number = msg.data[0];
                rt_kprintf("can rx: gear=%d, device_number=%d\n",info_use.gear,info_use.device_number);
                rt_mq_send(can_mq,&info_use,sizeof(info_use_t));
            }
        }
    }
}
static void can_return_state(void *parameters){
    while(1){
        /* condition1.normal: transmit state return per 1s                                */
        /* condition2.special: transmit state return without delay 
           when the state of devices are changed                */
        rt_sem_take(&can_semaphore,rt_tick_from_millisecond(1000));
        bool ret=my_can_transmit_state_return(Motor_get_speed(),led_get_brightness());
        if(!ret){
            rt_kprintf("transmit_state_return failed!\n");
        }
    }
}
static void link_watch_task(void *parameters){
    while(1){
        //check out per 100ms
        rt_thread_mdelay(100);
        bool alive_now=(rt_tick_t)(rt_tick_get()-last_time_tick)<=rt_tick_from_millisecond(600);
        if(alive_now!=alive){
            alive=alive_now;
            if(alive){
                LOG_I("esp32 node: alive restore");
            }
            else{
                Motor_stop();
                led_set_brightness(0);
                LOG_I("esp32 node: dead");
                rt_sem_release(&can_semaphore);
            }
        }
    }
}
static void Command_Handle_Task(void *parameters){
    info_use_t info_use_buffer={0};
    while(1){
        if(rt_mq_recv(can_mq,&info_use_buffer,sizeof(info_use_t),rt_tick_from_millisecond(100)) == RT_EOK){
            rt_err_t ret = handle_command(&info_use_buffer);
            if(ret == RT_EOK){
                rt_kprintf("handle_command: success!\n");
                bool ret = my_can_transmit_ack(&info_use_buffer);
                if(ret){
                    rt_kprintf("transmit_ack success!\n");
                }
                else{
                    rt_kprintf("transmit_ack failed!\n");
                }
            }
            else{
                rt_kprintf("handle_command:failed!\n");
            }
            rt_thread_mdelay(10);
        }
    }
}

int main(void)
{
    rt_kprintf("Hello RT-Thread!\n");

    LOG_I("RT-Thread %d.%d.%d test start",
          (int)((RTTHREAD_VERSION / 10000) % 100),
          (int)((RTTHREAD_VERSION / 100) % 100),
          (int)(RTTHREAD_VERSION % 100));

    /* 电机：TIM2_CH3 / PA2，20kHz；方向脚 PA4/PA5 */
    Motor_init();
    Motor_stop();

    /* LED：PB11，软件 PWM 调亮度 */
    led_init();
    led_set_brightness(0);

    /* CAN：PA11(RX) / PA12(TX)，500kbit/s */
    my_can_init();

    /* can_semaphore */
    rt_sem_init(&can_semaphore, "can_semaphore", 0, RT_IPC_FLAG_FIFO);

    can_mq = rt_mq_create("can_mq", sizeof(info_use_t), 8,RT_IPC_FLAG_FIFO);
    if(can_mq == RT_NULL){
        rt_kprintf("can_mq create failed\n");
        return -1;
    }

    rt_thread_t thread = rt_thread_create("can_task",can_Task, RT_NULL, 1024, 9, 10);
    if(thread == RT_NULL){
        rt_kprintf("can thread create failed\n");
        return -1;
    }
    rt_thread_startup(thread);

    thread = rt_thread_create("command_handle_task",Command_Handle_Task, RT_NULL, 1024, 10, 10);
    if(thread == RT_NULL){
        rt_kprintf("command_handle thread create failed\n");
        return -1;
    }
    rt_thread_startup(thread);

    thread = rt_thread_create("can_return_state_task",can_return_state, RT_NULL, 1024, 10, 10);
    if(thread == RT_NULL){
        rt_kprintf("can_return_state thread create failed\n");
        return -1;
    }
    rt_thread_startup(thread);

    thread = rt_thread_create("link_watch_task",link_watch_task, RT_NULL, 1024, 12, 10);
    if(thread == RT_NULL){
        rt_kprintf("link_watch thread create failed\n");
        return -1;
    }
    rt_thread_startup(thread);

    rt_kprintf("motor: msh 'motor <speed>'       speed = -255 ~ 255\n");
    rt_kprintf("led  : msh 'led <brightness>'    brightness = 0 ~ 255\n");
    rt_kprintf("can  : msh 'can_send' / 'can_recv' / 'can_probe'\n");


    while (1)
    {
        rt_thread_mdelay(1000);
    }

    return RT_EOK;
}
