#ifndef __HANDLE_COMMAND_H__
#define __HANDLE_COMMAND_H__
#include "board.h"
#include "my_can.h"

typedef struct table{
    int device_number;
    char *device_name;
    rt_err_t (*func)(int value);
}table_t;

rt_err_t handle_command(info_use_t *info_use);


#endif