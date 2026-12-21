#ifndef ROS_UART_H
#define ROS_UART_H

void uart_init(void);
void uart_putc(char c);
void uart_puts(const char *str);

#endif
