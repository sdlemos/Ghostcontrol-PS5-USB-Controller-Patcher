#include "host_int.h"
#include <assert.h>
#include <stdarg.h>
#include <string.h>

static int reject_scan_configuration;
static int optional_commands;
static int scan_requests;

void log_line(const char *format, ...) { (void)format; }
int hci_sync(host_t *host, unsigned op, const void *params, int length)
{
    (void)params; (void)length;
    if (op == 0x200B && reject_scan_configuration) {
        host->cc[5] = 0x0C;
        return 0;
    }
    return 1;
}

int send_cmd(host_t *host, unsigned op, const void *params, int length)
{
    (void)host; (void)params; (void)length;
    if (op == 0x200C) ++scan_requests;
    else ++optional_commands;
    return 1;
}

int main(void)
{
    host_t controller = {0};
    reject_scan_configuration = 1;
    le_setup(&controller);
    controller.pair_until = 60000;
    le_poll(&controller, 100);
    assert(!controller.le_ok && scan_requests == 0 && optional_commands == 0);

    memset(&controller, 0, sizeof controller);
    reject_scan_configuration = 0;
    le_setup(&controller);
    controller.pair_until = 60000;
    le_poll(&controller, 100);
    assert(controller.le_ok && scan_requests == 1 && optional_commands == 3);
    return 0;
}
