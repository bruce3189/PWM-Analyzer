#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
int main(int argc, char **argv) {
    int fd = -1;
    for (int j = 0; j < 64; j++) {
        char path[40];
        snprintf(path, sizeof path, "/dev/gpiochip%d", j);
        int c = open(path, O_RDONLY);
        if (c < 0)
            continue;
        struct gpiochip_info chip = {0};
        struct gpioline_info line = {.line_offset = 17};
        if (!ioctl(c, GPIO_GET_CHIPINFO_IOCTL, &chip) &&
            !ioctl(c, GPIO_GET_LINEINFO_IOCTL, &line)) {
            printf("%s %s %s\n", path, chip.label, line.name);
            if (strstr(chip.label, "rp1") && !strcmp(line.name, "GPIO17")) {
                fd = c;
                break;
            }
        }
        close(c);
    }
    if (fd < 0)
        return 2;
    if (argc == 1)
        return 0;
    if (argc != 4)
        return 3;
    int hz = atoi(argv[1]), duty = atoi(argv[2]), sec = atoi(argv[3]);
    if (hz < 1 || hz > 500 || duty < 10 || duty > 90 || sec < 1 || sec > 60)
        return 3;
    struct gpiohandle_request req = {.lineoffsets = {17},
                                     .flags = GPIOHANDLE_REQUEST_OUTPUT,
                                     .lines = 1,
                                     .consumer_label = "pulse-meter"};
    if (ioctl(fd, GPIO_GET_LINEHANDLE_IOCTL, &req)) {
        perror("gpio");
        return 4;
    }
    struct gpiohandle_data val = {0};
    long period = 1000000000L / hz, high = period * duty / 100;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    for (int i = 0; i < sec * hz * 2; i++) {
        val.values[0] = !(i % 2);
        if (ioctl(req.fd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &val))
            return 6;
        ts.tv_nsec += i % 2 ? period - high : high;
        if (ts.tv_nsec >= 1000000000) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000;
        }
        int ret;
        do {
            ret = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
        } while (ret == EINTR);
        if (ret)
            return 5;
    }
    close(req.fd);
    close(fd);
    printf("Requested %d Hz %d percent, %d cycles\n", hz, duty, hz * sec);
    return 0;
}
