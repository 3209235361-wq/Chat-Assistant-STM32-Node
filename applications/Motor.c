#include "Motor.h"
#include "drv_common.h"
#include "rtdevice.h"
#include <stdlib.h>

/*
 * 电机驱动（L298N / TB6612 之类）：
 *   PWMA -> PA2   = TIM2_CH3
 *   AIN1 -> PA4
 *   AIN2 -> PA5
 *
 * PA2 由 PWM 驱动自动配置成复用推挽（见 drivers/board.c 的 HAL_TIM_MspPostInit），
 * 所以这里不需要再 rt_pin_mode(PWMA)。
 */
#define AIN1_PIN    GET_PIN(A, 4)
#define AIN2_PIN    GET_PIN(A, 5)

#define MOTOR_PWM_DEVICE        "pwm2"
#define MOTOR_PWM_CHANNEL       3               /* TIM2_CH3 */
#define MOTOR_PWM_PERIOD_NS     50000           /* 50us -> 20kHz */

int motor_state[4]={MOTOR_CLOSE,MIDDLE_SPEED,DEFAULT_SPEED,MAX_SPEED};
char *motor_str_state[4]={ "Close","Middle","Default","Max" };

static struct rt_device_pwm *motor_pwm = RT_NULL;
static volatile int motor_speed = 0;    /* 0 ~ 255，只存绝对值（占空比档位） */

void Motor_init(void)
{
    rt_pin_mode(AIN1_PIN, PIN_MODE_OUTPUT);
    rt_pin_mode(AIN2_PIN, PIN_MODE_OUTPUT);
    Motor_stop();

    motor_pwm = (struct rt_device_pwm *)rt_device_find(MOTOR_PWM_DEVICE);
    if (motor_pwm == RT_NULL)
    {
        rt_kprintf("motor: pwm device %s not found\n", MOTOR_PWM_DEVICE);
        return;
    }

    rt_pwm_set(motor_pwm, MOTOR_PWM_CHANNEL, MOTOR_PWM_PERIOD_NS, 0);
    rt_pwm_enable(motor_pwm, MOTOR_PWM_CHANNEL);
}

void Motor_set_speed(int speed)
{
    rt_uint32_t pulse;
    int duty;

    if (speed > 255)
        speed = 255;
    else if (speed < -255)
        speed = -255;

    if (speed > 0)
    {
        rt_pin_write(AIN1_PIN, PIN_HIGH);
        rt_pin_write(AIN2_PIN, PIN_LOW);
        duty = speed;
    }
    else if (speed < 0)
    {
        rt_pin_write(AIN1_PIN, PIN_LOW);
        rt_pin_write(AIN2_PIN, PIN_HIGH);
        duty = -speed;
    }
    else
    {
        rt_pin_write(AIN1_PIN, PIN_LOW);
        rt_pin_write(AIN2_PIN, PIN_LOW);
        duty = 0;
    }

    motor_speed = duty;     /* 只记录正数档位，供 Motor_get_speed() 读取 */

    if (motor_pwm == RT_NULL)
        return;

    pulse = (rt_uint32_t)MOTOR_PWM_PERIOD_NS * duty / 255;
    rt_pwm_set(motor_pwm, MOTOR_PWM_CHANNEL, MOTOR_PWM_PERIOD_NS, pulse);
}

void Motor_stop(void)
{
    rt_pin_write(AIN1_PIN, PIN_LOW);
    rt_pin_write(AIN2_PIN, PIN_LOW);
    motor_speed = 0;

    if (motor_pwm != RT_NULL)
    {
        rt_pwm_set(motor_pwm, MOTOR_PWM_CHANNEL, MOTOR_PWM_PERIOD_NS, 0);
    }
}

void Motor_brake(void)
{
    rt_pin_write(AIN1_PIN, PIN_HIGH);
    rt_pin_write(AIN2_PIN, PIN_HIGH);
    motor_speed = 0;
}

int Motor_get_speed(void){
    return motor_speed;
}

#ifdef RT_USING_FINSH
#include <finsh.h>
static int motor(int argc, char **argv)
{
    int speed;

    if (argc < 2)
    {
        rt_kprintf("usage: motor <speed>   speed = -255 ~ 255\n");
        return -1;
    }

    speed = atoi(argv[1]);
    Motor_set_speed(speed);
    rt_kprintf("motor speed = %d\n", speed);
    return 0;
}
MSH_CMD_EXPORT(motor, set motor speed -255..255);
#endif
