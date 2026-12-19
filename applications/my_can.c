/*
 * can1 驱动封装 + 测试命令。
 *
 * 引脚 PA11(RX) / PA12(TX)，默认 500kbit/s（drivers/drv_can.c 配置）。
 * 硬件上需要外接 CAN 收发器（如 TJA1050）才能上总线；没有收发器时可以用
 * can_probe 做内部回环自检。
 *
 * msh 命令：
 *     can_send <id> [b0 ... b7]   发送一帧标准数据帧，id 支持 0x 前缀
 *     can_recv [count]            阻塞接收并打印帧，默认 1 帧，最多 20 帧
 *     can_probe                   内部回环自检，不需要外部收发器
 */

#include "my_can.h"
#include "board.h"

#ifdef BSP_USING_CAN

#include <rtthread.h>
#include <stdlib.h>

#define CAN_DEVICE_NAME "can1"
#define CAN_PROBE_ID 0x123

static rt_device_t can_dev = RT_NULL;
static struct rt_semaphore can_rx_sem;

const device_info_t devices_info[DEVICES_NUMBER] = {
    {.device_number = 0, .id = MOTOR_ID},
    {.device_number = 1, .id = LED_ID},
};
const Ack_Info ack_info[DEVICES_NUMBER] = {
    {.ack_id = IDENTICAL_ACK_ID, .ack = MOTOR_ACK, .device_number = MOTOR_NUMBER_T, .device_name = "MOTOR"},
    {.ack_id = IDENTICAL_ACK_ID, .ack = LED_ACK, .device_number = LED_NUMBER_T, .device_name = "LED"},
};

/*
 * bxCAN 只有在 CAN_RX 上连续检测到 11 个隐性位（高电平）后才会离开初始化
 * 模式。PA11 悬空或被拉低时 HAL_CAN_Start() 会超时，MSR.INAK 一直为 1。
 */
static bool can_ready(void)
{
    return (CAN1->MSR & CAN_MSR_INAK) == 0;
}

/*
 * rt_device_read 本身是非阻塞的（软件 FIFO 空就返回 0），阻塞等待要靠
 * rx_indicate：CAN 中断收完一帧后会回调这里，释放信号量唤醒接收线程。
 */
static rt_err_t can_rx_ind(rt_device_t dev, rt_size_t size)
{
    rt_sem_release(&can_rx_sem);
    return RT_EOK;
}

void my_can_init(void)
{
    if (can_dev != RT_NULL)
    {
        return;
    }

    can_dev = rt_device_find(CAN_DEVICE_NAME);
    if (can_dev == RT_NULL)
    {
        rt_kprintf("can: %s not found\n", CAN_DEVICE_NAME);
        return;
    }

    /* 先挂接收回调，避免 open 之后、挂回调之前丢唤醒 */
    rt_sem_init(&can_rx_sem, "canrx", 0, RT_IPC_FLAG_FIFO);
    rt_device_set_rx_indicate(can_dev, can_rx_ind);

    if (rt_device_open(can_dev, RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX) != RT_EOK)
    {
        rt_kprintf("can: open %s failed\n", CAN_DEVICE_NAME);
        can_dev = RT_NULL;
        return;
    }

    rt_device_control(can_dev, RT_CAN_CMD_SET_MODE, (void *)RT_CAN_MODE_NORMAL);

    struct rt_can_filter_item filter[1]={
        {
            .id = 0x100u<<18,
            .ide = 0,.rtr=0,
            .mode = 0,
            .mask = (0x77Eu)<<21 | 0x6,
            .hdr = 0
        }
    };
    struct rt_can_filter_config cfg = {
      .count = 1, .actived = 1, .items = filter,
    };
    rt_device_control(can_dev, RT_CAN_CMD_SET_FILTER, &cfg);


    if (can_ready())
    {
        rt_kprintf("can: %s ready (500kbit/s)\n", CAN_DEVICE_NAME);
    }
    else
    {
        rt_kprintf("can: %s init failed, PA11(RX) is low, check transceiver/bus\n",
                   CAN_DEVICE_NAME);
    }
}

bool my_can_transmit(struct rt_can_msg *msg)
{
    /* CAN 没启动时 rt_device_write 会一直重试，直接把发送挡掉 */
    if (can_dev == RT_NULL || msg == RT_NULL || msg->len > 8 || !can_ready())
    {
        return false;
    }

    return rt_device_write(can_dev, 0, msg, sizeof(struct rt_can_msg)) == sizeof(struct rt_can_msg);
}

/*
 * 阻塞接收：FIFO 里有帧就取一帧；没有就等 rx_indicate 发出的信号量。
 * timeout_ms = 0 时退化成非阻塞，RT_WAITING_FOREVER 时一直等。
 */
bool my_can_receive(struct rt_can_msg *msg, rt_int32_t timeout_ms)
{
    rt_tick_t start;

    if (can_dev == RT_NULL || msg == RT_NULL)
    {
        return false;
    }

    start = rt_tick_get();

    while (rt_device_read(can_dev, 0, msg, sizeof(struct rt_can_msg)) != sizeof(struct rt_can_msg))
    {
        rt_int32_t wait_ms = timeout_ms;
        rt_tick_t wait_tick;

        if (timeout_ms > 0)
        {
            wait_ms = timeout_ms - (rt_int32_t)(rt_tick_get() - start) * 1000 / RT_TICK_PER_SECOND;
            if (wait_ms <= 0)
            {
                return false;
            }
        }
        else if (timeout_ms == 0)
        {
            return false;
        }

        wait_tick = (wait_ms < 0) ? RT_WAITING_FOREVER : rt_tick_from_millisecond(wait_ms);
        if (rt_sem_take(&can_rx_sem, wait_tick) != RT_EOK)
        {
            return false;
        }
    }

    return true;
}

bool my_can_match(struct rt_can_msg *msg)
{
    if ( msg == RT_NULL || msg->len < 2)
    {
        return false;
    }

    for (int i = 0; i < DEVICES_NUMBER; i++)
    {
        if (msg->id == devices_info[i].id && msg->data[0] == devices_info[i].device_number)
        {
            return true;
        }
    }
    return false;
}

bool my_can_transmit_ack(info_use_t *info_use)
{
    struct rt_can_msg msg = {0};

    if ((unsigned)info_use->device_number >= DEVICES_NUMBER)
    {
        return false;
    }

    msg.id = ack_info[info_use->device_number].ack_id;
    msg.ide = RT_CAN_STDID;
    msg.rtr = RT_CAN_DTR;
    msg.len = 3;
    msg.data[0] = ack_info[info_use->device_number].ack;
    msg.data[1] = ack_info[info_use->device_number].device_number;
    msg.data[2] = info_use->gear;

    return my_can_transmit(&msg);
}

bool my_can_transmit_state_return(int gear0, int gear1){
    struct rt_can_msg msg={0};
    msg.id = STATE_RETURN_ID;
    msg.ide = RT_CAN_STDID;
    msg.rtr = RT_CAN_DTR;
    msg.len = 3;
    msg.data[0] = gear0;
    msg.data[1] = gear1;
    msg.data[2] = 0;

    return my_can_transmit(&msg);
}

#ifdef RT_USING_FINSH
#include <finsh.h>

static int can_send(int argc, char **argv)
{
    struct rt_can_msg msg = {0};
    int i, len;

    if (argc < 2)
    {
        rt_kprintf("usage: can_send <id> [b0 b1 ... b7]\n");
        return -1;
    }

    my_can_init();
    if (can_dev == RT_NULL)
    {
        return -1;
    }

    msg.id = (rt_uint32_t)strtoul(argv[1], RT_NULL, 0);
    msg.ide = RT_CAN_STDID;
    msg.rtr = RT_CAN_DTR;
    len = argc - 2;
    if (len > 8)
    {
        len = 8;
    }
    msg.len = len;
    for (i = 0; i < len; i++)
    {
        msg.data[i] = (rt_uint8_t)strtoul(argv[2 + i], RT_NULL, 0);
    }

    if (my_can_transmit(&msg))
    {
        rt_kprintf("can tx ok: id=0x%x len=%d\n", msg.id, len);
        return 0;
    }

    rt_kprintf("can tx failed\n");
    return -1;
}
MSH_CMD_EXPORT(can_send, send a standard CAN data frame: can_send <id> [b0..b7]);

static int can_recv(int argc, char **argv)
{
    struct rt_can_msg msg;
    int count = 1, i, k;

    if (argc >= 2)
    {
        count = atoi(argv[1]);
    }
    if (count <= 0)
    {
        count = 1;
    }
    if (count > 20)
    {
        count = 20;
    }

    my_can_init();
    if (can_dev == RT_NULL)
    {
        return -1;
    }

    for (i = 0; i < count; i++)
    {
        if (!my_can_receive(&msg, 3000)) /* 阻塞最多 3s */
        {
            rt_kprintf("can rx timeout (%d/%d)\n", i, count);
            break;
        }

        rt_kprintf("can rx: id=0x%x %s len=%d data=",
                   msg.id, msg.ide ? "EXT" : "STD", msg.len);
        for (k = 0; k < msg.len && k < 8; k++)
        {
            rt_kprintf("%02x ", msg.data[k]);
        }
        rt_kprintf("\n");
    }

    return 0;
}
MSH_CMD_EXPORT(can_recv, receive CAN frames (3s timeout each): can_recv [count]);

static int can_probe(int argc, char **argv)
{
    if(argc<2){
        rt_kprintf("usage: can_probe <id>\n");
        return -1;
    }
    rt_uint32_t id = (rt_uint32_t)strtoul(argv[1], RT_NULL, 0);

    struct rt_can_msg tx = {0};
    int i, ok = 0;
    rt_uint32_t rx_id = 0, rx_dlr = 0;
    int rx_len = 0;

    my_can_init();
    if (can_dev == RT_NULL)
    {
        return -1;
    }

    /*
     * can_task 一直阻塞等着收帧，回环帧一旦进驱动软件 FIFO 就会被它抢走，
     * 这里自检期间先关 RX 中断，让回环帧留在硬件 FIFO0，直接从寄存器读。
     */
    rt_device_control(can_dev, RT_DEVICE_CTRL_CLR_INT, (void *)RT_DEVICE_FLAG_INT_RX);
    rt_device_control(can_dev, RT_CAN_CMD_SET_MODE, (void *)RT_CAN_MODE_LOOPBACK);

    tx.id = id;
    tx.ide = RT_CAN_STDID;
    tx.rtr = RT_CAN_DTR;
    tx.len = 8;
    for (i = 0; i < 8; i++)
    {
        tx.data[i] = (rt_uint8_t)i;
    }

    if (!my_can_transmit(&tx))
    {
        rt_kprintf("can send failed\n");
        goto out;
    }

    rt_thread_mdelay(50);

    if (CAN1->RF0R & CAN_RF0R_FMP0)
    {
        rx_id = (CAN1->sFIFOMailBox[0].RIR & CAN_RI0R_STID) >> CAN_RI0R_STID_Pos;
        rx_len = CAN1->sFIFOMailBox[0].RDTR & CAN_RDT0R_DLC;
        rx_dlr = CAN1->sFIFOMailBox[0].RDLR;
        CAN1->RF0R |= CAN_RF0R_RFOM0;   /* 释放 FIFO0 输出邮箱 */
    }

    if (rx_id == id && rx_len == 8)
    {
        rt_kprintf("can loopback ok: id=0x%x len=%d data=%d %d %d %d\n",
                   rx_id, rx_len, rx_dlr & 0xff, (rx_dlr >> 8) & 0xff,
                   (rx_dlr >> 16) & 0xff, (rx_dlr >> 24) & 0xff);
        ok = 1;
    }
    else
    {
        rt_kprintf("can loopback failed\n");
    }

out:
    rt_device_control(can_dev, RT_CAN_CMD_SET_MODE, (void *)RT_CAN_MODE_NORMAL);
    rt_device_control(can_dev, RT_DEVICE_CTRL_SET_INT, (void *)RT_DEVICE_FLAG_INT_RX);
    return ok ? 0 : -1;
}
MSH_CMD_EXPORT(can_probe, can1 500kbit/s internal loopback self-test);

#endif /* RT_USING_FINSH */
#endif /* BSP_USING_CAN */
