/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "host.c"
#include "../../src/gc_bluetooth.h"

#include <assert.h>

typedef struct {
    unsigned inquiries, cancels, disconnects;
    int refuse_disconnect;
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
    if (op == OP_DISCONNECT) {
        if (radio->refuse_disconnect) return 0;
        ++radio->disconnects;
    }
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

static void test_saved_preferences(void)
{
    const unsigned char first[6] = {1, 2, 3, 4, 5, 6};
    const unsigned char second[6] = {1, 2, 3, 4, 5, 7};
    host_storage state;
    FakeRadio radio;
    start(&state, &radio, 60);
    host_t *host = &state.host;
    strcpy(host->db_path, "preferences.db");

    db_rec *a = db_put(host, first), *b = db_put(host, second);
    a->key[0] = 0x12;
    b->key[0] = 0x34;
    assert(db_save(host));
    db_load(host);
    host_paired_info paired[2];
    assert(host_paired_get(host, 0, paired) && !paired[0].preference.nickname[0]);

    const GcBtPreference preferences = {.nickname = "Living room", .user_id = 22, .profile_id = "ds4-alt"};
    assert(host_set_preference(host, second, &preferences, GC_BT_PREF_NICKNAME));
    assert(host_set_preference(host, second, &preferences, GC_BT_PREF_USER | GC_BT_PREF_PROFILE));
    assert(host_has_saved_bonds(host->db_path));
    assert(host_saved_list(host->db_path, paired, 2) == 2);
    assert(!paired[0].preference.nickname[0] && !paired[0].preference.user_id);
    assert(!strcmp(paired[1].preference.nickname, "Living room"));
    assert(paired[1].preference.user_id == 22);
    assert(!strcmp(paired[1].preference.profile_id, "ds4-alt"));
    db_load(host);
    assert(db_find(host, first)->key[0] == 0x12 && db_find(host, second)->key[0] == 0x34);

    memcpy(host->links[0].addr, first, 6);
    host->links[1] = (link_t){.used = 1, .connected = 1, .ready = 1, .handle = 3};
    memcpy(host->links[1].addr, second, 6);
    radio.refuse_disconnect = 1;
    assert(!host_disconnect(host, second) && !host->links[1].disconnecting);
    radio.refuse_disconnect = 0;
    assert(host_disconnect(host, second));
    assert(radio.disconnects == 1 && host_has_saved_bonds(host->db_path));
    assert(!host_disconnect(host, second));
    const unsigned char refused[] = {0x05, 4, 0x0c, 3, 0, 0};
    on_event(host, refused, sizeof refused);
    assert(host->links[1].connected);
    assert(host_disconnect(host, second));
    const unsigned char disconnected[] = {0x05, 4, 0, 3, 0, 0x13};
    on_event(host, disconnected, sizeof disconnected);
    assert(host_paired_get(host, 1, paired) && !paired[0].connected);
    assert(!strcmp(paired[0].preference.nickname, "Living room"));

    const GcBtPreference cleared = {0};
    assert(host_saved_update(host->db_path, second, &cleared, GC_BT_PREF_USER));
    db_load(host);
    assert(host_paired_get(host, 1, paired) && !paired[0].preference.user_id);
    assert(!strcmp(paired[0].preference.nickname, "Living room"));
    assert(host_forget(host, second));
    assert(host_saved_list(host->db_path, paired, 2) == 1);
    assert(!memcmp(paired[0].addr, first, 6));
    assert(!paired[0].preference.profile_id[0]);
    assert(remove(host->db_path) == 0);
}

static void test_le_disconnect_waits_before_reconnecting(void)
{
    const unsigned char address[6] = {1, 2, 3, 4, 5, 6};
    host_storage state;
    FakeRadio radio;
    start(&state, &radio, 60);
    host_t *host = &state.host;
    host->le_ok = 1;
    db_put(host, address)->le = 1;
    link_t *link = link_new(host, address);
    assert(link);
    link->le = link->connected = link->ready = 1;
    link->handle = 3;

    assert(host_disconnect(host, address));
    const unsigned char disconnected[] = {0x05, 4, 0, 3, 0, 0x13};
    on_event(host, disconnected, sizeof disconnected);
    assert(!link_by_addr(host, address));
    assert(db_find(host, address));

    unsigned char advert[] = {0x02, 1, 0, 0, 1, 2, 3, 4, 5, 6, 0, 0};
    le_on_meta(host, advert, sizeof advert);
    assert(!link_by_addr(host, address));
    milliseconds += 10000;
    le_on_meta(host, advert, sizeof advert);
    assert(link_by_addr(host, address));
    assert(host->links[0].connected && host->links[0].handle == 2);
}

static void test_forget_ignores_late_link_key(void)
{
    const unsigned char address[6] = {1, 2, 3, 4, 5, 6};
    host_storage state;
    FakeRadio radio;
    start(&state, &radio, 60);
    host_t *host = &state.host;
    strcpy(host->db_path, "forget.db");
    db_put(host, address)->key[0] = 1;
    assert(db_save(host));

    link_t *link = link_new(host, address);
    assert(link);
    link->connected = 1;
    link->handle = 3;
    assert(host_forget(host, address));
    unsigned char new_key[25] = {0x18, 23};
    memcpy(new_key + 2, address, sizeof address);
    new_key[8] = 2;
    on_event(host, new_key, sizeof new_key);
    assert(!db_find(host, address) && !host_has_saved_bonds(host->db_path));
    assert(remove(host->db_path) == 0);
}

static void test_saved_native_pad_is_left_to_console(void)
{
    const unsigned char address[6] = {1, 2, 3, 4, 5, 6};
    host_storage state;
    FakeRadio radio;
    start(&state, &radio, 60);
    host_t *host = &state.host;
    strcpy(host->db_path, "native-pad.db");
    db_rec *bond = db_put(host, address);
    bond->vid = 0x054c;
    bond->pid = 0x0ce6;
    assert(db_save(host));

    const unsigned char incoming[] = {0x04, 10, 1, 2, 3, 4, 5, 6, 8, 0x25, 0, 1};
    on_event(host, incoming, sizeof incoming);
    assert(!link_by_addr(host, address));
    link_t *link = link_new(host, address);
    assert(link);
    link->ready = link->connected = 1;
    link->handle = 3;
    assert(!host_disconnect(host, address));
    assert(host_forget(host, address));
    assert(!host_has_saved_bonds(host->db_path));
    assert(radio.disconnects == 0 && link->connected);
    assert(remove(host->db_path) == 0);
}

static void test_saved_preference_request(void)
{
    const char selector[] = "00112233445566778899aabbccddeeff";
    char device[GC_BT_DEVICE_MAX], argument[140], response[4096];
    GcBtPreference preference;
    snprintf(argument, sizeof argument, "%s|22", selector);
    assert(gc_bluetooth_parse_preference(argument, GC_BT_PREF_USER, device, &preference) == 0);
    assert(!strcmp(device, selector) && preference.user_id == 22);
    snprintf(argument, sizeof argument, "%s|ds4-alt", selector);
    assert(gc_bluetooth_parse_preference(argument, GC_BT_PREF_PROFILE, device, &preference) == 0);
    assert(!strcmp(preference.profile_id, "ds4-alt"));
    const char rename[] = "30303131323233333434353536363737383839396161626263636464656566667c506164207c2032";
    assert(gc_bluetooth_parse_preference(rename, GC_BT_PREF_NICKNAME, device, &preference) == 0);
    assert(!strcmp(preference.nickname, "Pad | 2"));
    assert(gc_bluetooth_parse_preference("aabb00", GC_BT_PREF_NICKNAME, device, &preference) != 0);

    GcBtStatus status = {.paired_count = 1, .controller_count = 1};
    memcpy(status.paired[0].device, selector, sizeof selector);
    status.paired[0].preference = preference;
    memset(status.paired[0].addr, 0xab, 6);
    memset(status.controllers[0].addr, 0xab, 6);
    assert(gc_bluetooth_format_status(&status, response, sizeof response) == 0);
    assert(strstr(response, selector) && strstr(response, "Pad | 2"));
    assert(!strstr(response, "AB:AB:AB:AB:AB:AB") && !strstr(response, "\"address\""));
}

static void test_saved_store_only_opens_regular_paths(void)
{
    const unsigned char address[6] = {1, 2, 3, 4, 5, 6};
    host_t host = {0};
    strcpy(host.db_path, "store.db");
    db_put(&host, address)->key[0] = 1;
    assert(db_save(&host));
    assert(symlink(host.db_path, "store-link.db") == 0);
    host_paired_info saved;
    assert(!host_saved_list("store-link.db", &saved, 1));
    assert(!host_saved_update("store-link.db", address, NULL, 0));
    assert(host_saved_list(host.db_path, &saved, 1) == 1);
    assert(remove("store-link.db") == 0);
    assert(remove(host.db_path) == 0);
}

int main(void)
{
    ph_clock_hook = test_clock;
    test_saved_preferences();
    test_forget_ignores_late_link_key();
    test_saved_native_pad_is_left_to_console();
    test_le_disconnect_waits_before_reconnecting();
    test_saved_preference_request();
    test_saved_store_only_opens_regular_paths();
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
