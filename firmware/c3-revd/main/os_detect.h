#pragma once
// Tells each PC's OS from its Bluetooth link (see os_detect.c).
typedef void (*os_detect_report_t)(int host, const char *line);
void os_detect_init(os_detect_report_t report);  // after hogp_init
void os_detect_resend(void);                     // tell the OS detected on each PC again
