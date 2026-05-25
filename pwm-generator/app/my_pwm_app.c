#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>

void print_usage(char *prog_name)
{
    printf("Usage:\n");
    printf("  Read mode:  %s <device> read\n", prog_name);
    printf("  Write mode: %s <device> write <status> <freq> <duty>\n", prog_name);
    printf("\n");
    printf("Examples:\n");
    printf("  %s /dev/my_pwm read\n", prog_name);
    printf("  %s /dev/my_pwm write ON 1000000 50\n", prog_name);
    printf("  %s /dev/my_pwm write OFF 1000000 0\n", prog_name);
    printf("  %s /dev/my_pwm write 1 1000000 50\n", prog_name);  // 数字格式也支持
    printf("\n");
    printf("Parameters:\n");
    printf("  device: /dev/my_pwm or other pwm device path\n");
    printf("  status: ON/OFF or 1/0\n");
    printf("  freq:   1 - 100000000 Hz (1Hz to 100MHz)\n");
    printf("  duty:   0 - 100 %%\n");
}

int do_read(int fd)
{
    char buf[100] = {0};
    unsigned int status, freq, duty;
    ssize_t n;
    
    n = read(fd, buf, sizeof(buf) - 1);
    if (n < 0) {
        perror("Read failed");
        return -1;
    }
    
    buf[n] = '\0';
    
    // 解析驱动返回的数据
    if (sscanf(buf, "%u %u %u", &status, &freq, &duty) == 3) {
        printf("PWM Status:\n");
        printf("  State: %s\n", status ? "ON" : "OFF");
        printf("  Frequency: %u Hz\n", freq);
        printf("  Duty Cycle: %u %%\n", duty);
    } else {
        printf("Raw data: %s\n", buf);
    }
    
    return 0;
}

int do_write(int fd, char *status_str, unsigned long freq, unsigned long duty)
{
    char buf[100];
    unsigned long status;
    int len;
    ssize_t n;
    
    // 转换状态字符串为数字
    if (strcmp(status_str, "ON") == 0 || strcmp(status_str, "on") == 0 ||
        strcmp(status_str, "1") == 0) {
        status = 1;
    } else if (strcmp(status_str, "OFF") == 0 || strcmp(status_str, "off") == 0 ||
               strcmp(status_str, "0") == 0) {
        status = 0;
    } else {
        fprintf(stderr, "Error: Invalid status '%s' (must be ON/OFF or 1/0)\n", status_str);
        return -1;
    }
    
    // 参数范围检查
    if (freq == 0) {
        fprintf(stderr, "Error: Frequency must be > 0\n");
        return -1;
    }
    
    if (freq > 100000000) {
        fprintf(stderr, "Error: Frequency %lu Hz is too high (max 100000000 Hz)\n", freq);
        return -1;
    }
    
    if (duty > 100) {
        fprintf(stderr, "Error: Duty cycle %lu%% is invalid (must be 0-100)\n", duty);
        return -1;
    }
    
    // 格式化数据：驱动期望 "status freq duty" 三个数字
    len = snprintf(buf, sizeof(buf), "%lu %lu %lu", status, freq, duty);
    
    printf("Sending: %s (len=%d)\n", buf, len);
    
    n = write(fd, buf, len);
    if (n < 0) {
        perror("Write failed");
        return -1;
    }
    
    printf("Write success! Sent %zd bytes\n", n);
    return 0;
}

int main(int argc, char **argv)
{
    int fd;
    int ret = 0;
    
    // 检查参数数量
    if (argc < 3) {
        print_usage(argv[0]);
        return -1;
    }
    
    // 打开设备
    fd = open(argv[1], O_RDWR);
    if (fd < 0) {
        perror("Failed to open device");
        printf("Make sure the driver is loaded and %s exists\n", argv[1]);
        return -1;
    }
    printf("Device %s opened successfully\n", argv[1]);
    
    // 处理命令
    if (strcmp(argv[2], "read") == 0) {
        if (argc != 3) {
            fprintf(stderr, "Error: 'read' takes no extra arguments\n");
            print_usage(argv[0]);
            ret = -1;
            goto close_device;
        }
        ret = do_read(fd);
        
    } else if (strcmp(argv[2], "write") == 0) {
        // write 需要 5 个参数: prog device write status freq duty
        if (argc < 6) {
            fprintf(stderr, "Error: 'write' needs status, freq and duty\n");
            fprintf(stderr, "Usage: %s %s write <status> <freq> <duty>\n", 
                    argv[0], argv[1]);
            ret = -1;
            goto close_device;
        }
        
        // 转换参数
        // argv[3] = status (ON/OFF 或 1/0)
        // argv[4] = freq
        // argv[5] = duty
        char *endptr;
        unsigned long freq, duty;
        
        errno = 0;
        freq = strtoul(argv[4], &endptr, 10);
        if (errno == ERANGE) {
            fprintf(stderr, "Error: Frequency %s is too large\n", argv[4]);
            ret = -1;
            goto close_device;
        }
        if (endptr == argv[4] || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid frequency '%s' (must be a number)\n", argv[4]);
            ret = -1;
            goto close_device;
        }
        
        errno = 0;
        duty = strtoul(argv[5], &endptr, 10);
        if (errno == ERANGE) {
            fprintf(stderr, "Error: Duty cycle %s is too large\n", argv[5]);
            ret = -1;
            goto close_device;
        }
        if (endptr == argv[5] || *endptr != '\0') {
            fprintf(stderr, "Error: Invalid duty cycle '%s' (must be a number)\n", argv[5]);
            ret = -1;
            goto close_device;
        }
        
        ret = do_write(fd, argv[3], freq, duty);
        
    } else {
        fprintf(stderr, "Error: Unknown command '%s'\n", argv[2]);
        print_usage(argv[0]);
        ret = -1;
    }
    
close_device:
    close(fd);
    return ret;
}