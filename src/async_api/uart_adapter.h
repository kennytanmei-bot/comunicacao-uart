#ifndef AULA10_UART_ADAPTER_H
#define AULA10_UART_ADAPTER_H

#include <zephyr/device.h>

DEVICE_DECLARE(aula10_uart_async);

#define AULA10_UART_ASYNC DEVICE_GET(aula10_uart_async)

#endif
