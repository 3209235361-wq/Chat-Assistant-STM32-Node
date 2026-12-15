#include "led.h"
#include "drv_common.h"
#include "rtdevice.h"

/*
 * 板载 LED 在 PB11。PB11 唯一的硬件 PWM 通道是 TIM2_CH4，但 TIM2 完全重映射
 * 会把 CH3 从 PA2 移到 PB10，和电机 PWMA 冲突；所以 LED 这里用软件 PWM：
 * 1ms 一个 tick，10 tick 一个周期（100Hz），亮度接口 0~255，实际分 10 档。
 *
 * 如果换成 PA3（TIM2_CH4 无需重映射）或其它空闲的定时器引脚，可以改成硬件 PWM，
 * 亮度能做得更细腻。
 */
#define LED_PIN             GET_PIN(B, 11)
#define LED_PWM_TICKS       10                  /* 10ms period -> 100Hz */
#define LED_ACTIVE_HIGH     0                   /* 1: 高电平点亮，0: 低电平点亮 */

#define LED_ON_LEVEL        (LED_ACTIVE_HIGH ? PIN_HIGH : PIN_LOW)
#define LED_OFF_LEVEL       (LED_ACTIVE_HIGH ? PIN_LOW : PIN_HIGH)

int led_state[4]={LED_CLOSE,LED_MIDDLE_BRIGHTNESS,LED_DEFAULT_BRIGHTNESS,LED_MAX_BRIGHTNESS};
char *led_str_state[4]={ "Close","Middle","Default","Max" };

static volatile int led_duty = 0;               /* 0 ~ 255 */
static rt_thread_t led_tid = RT_NULL;

static void led_thread_entry(void *parameter)
{
    int tick = 0;

    while (1)
    {
        int on_ticks = (led_duty * LED_PWM_TICKS + 127) / 255;

        rt_pin_write(LED_PIN, (tick < on_ticks) ? LED_ON_LEVEL : LED_OFF_LEVEL);

        tick++;
        if (tick >= LED_PWM_TICKS)
        {
            tick = 0;
        }

        rt_thread_mdelay(1);
    }
}

void led_init(void)
{
    rt_pin_mode(LED_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(LED_PIN, LED_OFF_LEVEL);

    if (led_tid == RT_NULL)
    {
        led_tid = rt_thread_create("led", led_thread_entry, RT_NULL, 512, 25, 10);
        if (led_tid != RT_NULL)
        {
            rt_thread_startup(led_tid);
        }
        else
        {
            rt_kprintf("led: create thread failed\n");
        }
    }
}

void led_set_brightness(int brightness)
{
    if (brightness < 0)
        brightness = 0;
    else if (brightness > 255)
        brightness = 255;

    led_duty = brightness;
}

int led_get_brightness(void)
{
    return led_duty;
}

#ifdef RT_USING_FINSH
#include <finsh.h>
#include <stdlib.h>
static int led(int argc, char **argv)
{
    int brightness;

    if (argc < 2)
    {
        rt_kprintf("usage: led <brightness>   brightness = 0 ~ 255\n");
        return -1;
    }

    brightness = atoi(argv[1]);
    led_set_brightness(brightness);
    rt_kprintf("led brightness = %d\n", brightness);
    return 0;
}
MSH_CMD_EXPORT(led, set led brightness 0..255);
#endif
