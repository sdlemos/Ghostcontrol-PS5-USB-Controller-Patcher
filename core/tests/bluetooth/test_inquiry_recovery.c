/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "host.c"

#include <assert.h>

typedef struct {
    unsigned inquiries, cancels, disconnects;
    unsigned char event[6];
    int event_len;
} FakeRadio;

static long milliseconds;
static long test_clock(void) { return milliseconds; }

void log_line(const char *format, ...) { (void)format; }

static int command(void *context, unsigned op, const void *arguments, int length)
{
    FakeRadio *radio = context;
    (void)arguments;
    (void)length;
    if (op == OP_INQUIRY) ++radio->inquiries;
    if (op == OP_INQUIRY_CANCEL) ++radio->cancels;
    if (op == OP_DISCONNECT) ++radio->disconnects;
    return 1;
}

static int pump_radio(void *context, int timeout)
{
    (void)context;
    (void)timeout;
    return 0;
}

static int receive(void *context, int *kind, unsigned char *packet, int capacity)
{
    FakeRadio *radio = context;
    int len = radio->event_len;
    assert(len <= capacity);
    *kind = HCI_PACKET_EVENT;
    memcpy(packet, radio->event, (size_t)len);
    radio->event_len = 0;
    return len;
}

static int close_radio(void *context) { (void)context; return 0; }

static void at(host_t *host, long now)
{
    milliseconds = now;
    /* The first pad still provides regular traffic, like the field capture. */
    host->last_rx = now;
    host_poll(host, 0);
}

static void reply(FakeRadio *radio, unsigned char event, unsigned op, unsigned char status)
{
    if (event == 0x0F) {
        unsigned char packet[] = {event, 4, status, 1, (unsigned char)op, (unsigned char)(op >> 8)};
        memcpy(radio->event, packet, sizeof packet);
    } else {
        unsigned char packet[] = {event, 4, 1, (unsigned char)op, (unsigned char)(op >> 8), status};
        memcpy(radio->event, packet, sizeof packet);
    }
    radio->event_len = sizeof radio->event;
}

static void start(host_storage *state, FakeRadio *radio, int pairing_seconds)
{
    static const hci_ops ops = {
        .cmd = command, .pump = pump_radio, .next_packet = receive,
        .close_checked = close_radio
    };
    memset(state, 0, sizeof *state);
    memset(radio, 0, sizeof *radio);
    host_t *host = &state->host;
    host->hci = (hci_t){&ops, radio};
    host->scan_set = -1;
    host->links[0] = (link_t){
        .used = 1, .connected = 1, .ready = 1, .handle = 2,
        .auth_ok = 1, .enc_on = 1, .ids_known = 1,
        .prof = profile_find(0x054c, 0x05c4),
        .ctrl = {.st = CH_OPEN}, .intr = {.st = CH_OPEN}
    };
    assert(host->links[0].prof);
    milliseconds = 1000;
    assert(host_pair(host, pairing_seconds));
    at(host, 1000);
    assert(radio->inquiries == 1);
    reply(radio, 0x0F, OP_INQUIRY, 0);
    at(host, 1001);
}

static void test_saved_controller(void)
{
    const unsigned char address[6] = {1, 2, 3, 4, 5, 6};
    host_storage state;
    FakeRadio radio;
    host_t *host = &state.host;
    start(&state, &radio, 60);
    strcpy(host->db_path, "controllers.db");
    host->pair_until = 0;
    assert(!host_has_saved_bonds(host->db_path));
    assert(db_save(host));
    assert(!host_has_saved_bonds(host->db_path));
    db_rec *bond = db_put(host, address);
    assert(bond);
    bond->vid = 0x054c;
    bond->pid = 0x05c4;
    assert(db_save(host));
    assert(host_has_saved_bonds(host->db_path));

    memset(host->db, 0, sizeof host->db);
    db_load(host);
    assert(host_paired_count(host) == 1);
    unsigned char incoming[] = {0x04, 10, 1, 2, 3, 4, 5, 6, 8, 0x25, 0, 1};
    on_event(host, incoming, sizeof incoming);
    link_t *reconnect = link_by_addr(host, address);
    assert(reconnect && reconnect->remote_pending == 2 && !reconnect->pairing);
    const unsigned char complete[] = {0x03, 11, 0, 3, 0, 1, 2, 3, 4, 5, 6, 1, 0};
    on_event(host, complete, sizeof complete);
    assert(reconnect->connected);
    const unsigned char rejected[] = {0x06, 3, 0x22, 3, 0};
    on_event(host, rejected, sizeof rejected);
    assert(radio.disconnects == 1 && db_find(host, address));
    db_load(host);
    assert(host_paired_count(host) == 1 && db_find(host, address));

    assert(host_forget(host, address));
    assert(!host_has_saved_bonds(host->db_path));
    assert(remove(host->db_path) == 0);
}

int main(void)
{
    ph_clock_hook = test_clock;
    host_storage state;
    FakeRadio radio;
    host_t *host = &state.host;
    const long timed_out = 1001 + T_INQUIRY_WATCHDOG;

    start(&state, &radio, 60);
    at(host, timed_out);
    assert(radio.cancels == 1 && radio.inquiries == 1);
    at(host, timed_out + T_INQUIRY_RETRY - 1);
    assert(radio.inquiries == 1);
    at(host, timed_out + T_INQUIRY_RETRY);
    assert(radio.inquiries == 2);
    reply(&radio, 0x0F, OP_INQUIRY, 0x0C);
    at(host, timed_out + T_INQUIRY_RETRY + 1);
    assert(radio.inquiries == 2);
    host->closing = 1;
    const char *blocker = host_release_blocker(host);
    assert(blocker && !strcmp(blocker, "bt_inquiry_shutdown_pending"));
    host->closing = 0;
    at(host, timed_out + 2 * T_INQUIRY_RETRY + 1);
    assert(radio.inquiries == 3);
    reply(&radio, 0x0F, OP_INQUIRY, 0);
    at(host, timed_out + 2 * T_INQUIRY_RETRY + 2);
    assert(host->inquiring && host->links[0].ready && radio.disconnects == 0);

    start(&state, &radio, 60);
    at(host, timed_out);
    reply(&radio, 0x0E, OP_INQUIRY_CANCEL, 0);
    at(host, timed_out + 1);
    assert(radio.inquiries == 2 && radio.cancels == 1);

    start(&state, &radio, 60);
    at(host, timed_out);
    reply(&radio, 0x0E, OP_INQUIRY_CANCEL, 0x0C);
    at(host, timed_out + 1);
    assert(radio.inquiries == 1);
    at(host, timed_out + T_INQUIRY_RETRY);
    assert(radio.inquiries == 2);
    const unsigned char late_complete[] = {0x01, 1, 0};
    memcpy(radio.event, late_complete, sizeof late_complete);
    radio.event_len = sizeof late_complete;
    at(host, timed_out + T_INQUIRY_RETRY + 1);
    assert(radio.inquiries == 2 && host->inquiring);
    reply(&radio, 0x0F, OP_INQUIRY, 0);
    at(host, timed_out + T_INQUIRY_RETRY + 2);
    assert(host->inquiring && host->links[0].ready && radio.disconnects == 0);

    start(&state, &radio, 12);
    at(host, timed_out);
    at(host, timed_out + T_INQUIRY_RETRY + 1);
    assert(radio.inquiries == 1 && host->links[0].ready && radio.disconnects == 0);
    test_saved_controller();
    return 0;
}
