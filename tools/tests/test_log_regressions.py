#!/usr/bin/env python3
"""Run production bond-store, forget and inquiry routines without PS5 hardware."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'core/src/bt/host.c').read_text()

def extract_function(text: str, signature: str) -> str:
    start = text.index(signature)
    brace = text.index('{', start)
    depth = 0
    for pos in range(brace, len(text)):
        if text[pos] == '{':
            depth += 1
        elif text[pos] == '}':
            depth -= 1
            if depth == 0:
                return text[start:pos + 1]
    raise RuntimeError(f'unterminated function: {signature}')

# Preserve the real private layout because start_inquiry() casts host_t to it.
layout_start = source.index('typedef struct {')
layout_end = source.index('} host_storage;', layout_start) + len('} host_storage;')
layout = source[layout_start:layout_end]
find = extract_function(source, 'db_rec *db_find(')
forget = extract_function(source, 'int db_forget(')
store = source[source.index('static int db_make_parent('):source.index('static void db_load(')]
start = extract_function(source, 'static void start_inquiry(')
security = extract_function(source, 'static int classic_security_step(')
auth_refused = extract_function(source, 'static void classic_auth_refused(')
frame_dispatch = extract_function(source, 'void link_input(')
disconnect = extract_function(source, 'static int send_link_disconnect(') + '\n' + extract_function(source, 'void link_disconnect(')
diag = extract_function(source, 'void host_diag_get(')
pair = extract_function(source, 'int host_pair(')
lookup = (extract_function(source, 'link_t *link_by_addr(') + '\n' +
          extract_function(source, 'static link_t *link_by_handle('))
cancel_call = extract_function(source, 'static void cancel_call_to(')
create_status = '\n'.join(extract_function(source, name) for name in (
    'static void classic_pair_result(', 'static link_t *outgoing_classic(', 'static void hold_add(',
    'static void report_existing_link(', 'static void classic_create_status('))
late_completion = extract_function(source, 'if (l->cancel_requested && ev[2] == 0)')
status = source.split('if (len >= 6 && le16(ev + 4) == OP_INQUIRY) {', 1)[1].split(
    '\n        /* A refused Inquiry Cancel', 1)[0]

harness = r'''
#include "host_int.h"
#include "util.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
void log_line(const char *fmt, ...) { (void)fmt; }
const char *addr_str(const unsigned char *a) { (void)a; return "test-pad"; }
static long clock_ms;
long now_ms(void) { return clock_ms; }
LAYOUT
static int fake_send_ok = 1, sends;
static unsigned last_op;
int send_cmd(host_t *h, unsigned op, const void *data, int size) {
    (void)h; (void)data; (void)size; ++sends; last_op = op; return fake_send_ok;
}
FIND
STORE
FORGET
START
SECURITY
AUTH_REFUSED
static int frees;
void link_free(host_t *h, link_t *l) {
    (void)h;
    ++frees;
    memset(l, 0, sizeof *l);
}
LINK_CANCEL
LOOKUP
CANCEL_CALL
CREATE_STATUS
static void late_classic_completion(host_t *h, link_t *l, const unsigned char *ev) {
    do { LATE_COMPLETION } while (0);
}
HOST_DIAG
HOST_PAIR_BEGIN
int slot_of(host_t *h, const link_t *l) { return (int)(l - h->links); }
static host_origin captured_origin(host_t *h, const link_t *l) {
    (void)h; (void)l;
    return (host_origin){ .occurrence = 5, .handle = 7 };
}
static int combined_frames, state_frames, raw_frames;
static int parse_test_pad(void *context, const unsigned char *bytes, int length, pad_state *out) {
    (void)context;
    assert(length == 1);
    if (bytes[0] == 0xff) return PARSE_NONE;
    out->buttons = bytes[0];
    return PARSE_FULL;
}
static void checked_state(void *context, int slot, const host_origin *origin, const pad_state *state) {
    (void)context;
    assert(slot == 0 && origin->occurrence == 5 && state->buttons == 3);
    ++state_frames;
}
static void checked_raw(void *context, int slot, const host_origin *origin, const uint8_t *raw, int length) {
    (void)context;
    assert(slot == 0 && origin->occurrence == 5 && length == 1 && (raw[0] == 3 || raw[0] == 0xff));
    ++raw_frames;
}
static void checked_frame(void *context, int slot, const host_origin *origin,
                          const pad_state *state, const uint8_t *raw, int length) {
    (void)context;
    assert(slot == 0 && origin->occurrence == 5 && length == 1 && raw[0] == state->buttons);
    ++combined_frames;
}
FRAME_DISPATCH
static void inquiry_status(host_t *h, unsigned char code) {
    unsigned char ev[6] = {0}; ev[2] = code;
    ev[4] = (unsigned char)(OP_INQUIRY & 0xff);
    ev[5] = (unsigned char)((OP_INQUIRY >> 8) & 0xff);
    int len = (int)sizeof ev;
    if (len >= 6 && le16(ev + 4) == OP_INQUIRY) {
    STATUS
}
int main(void) {
    char work[] = "/tmp/ghostcontrol-store-XXXXXX";
    assert(mkdtemp(work));
    host_t h = {0};
    snprintf(h.db_path, sizeof h.db_path, "%s/service/bt/controllers.db", work);
    h.ndb = 2;
    h.db[0].addr[0] = 0x42; h.db[0].key[0] = 0xab;
    h.db[1].addr[0] = 0x43; h.db[1].key[0] = 0xcd;
    assert(db_save(&h)); /* Missing parents are created. */
    assert(db_find(&h, h.db[0].addr) != NULL);
    unsigned char forget_addr[6] = {0x42};
    assert(db_forget(&h, forget_addr));
    assert(h.ndb == 1 && h.db[0].addr[0] == 0x43);
    FILE *f = fopen(h.db_path, "rb"); assert(f);
    unsigned char bytes[8 + DB_REC];
    assert(fread(bytes, 1, sizeof bytes, f) == sizeof bytes);
    assert(fgetc(f) == EOF); assert(fclose(f) == 0);
    assert(!memcmp(bytes, DB_MAGIC, 8));
    assert(bytes[8] == 0x43 && bytes[14] == 0xcd);
    unsigned char absent[6] = {0xee};
    assert(db_forget(&h, absent)); /* Forgetting an absent address is idempotent. */

    /* A failed write must leave the in-memory database consistent with the
       still-existing persistent record; it must not report a successful forget. */
    strcpy(h.db_path, "/dev/null/controllers.db");
    unsigned char keep_addr[6] = {0x43};
    assert(db_forget(&h, keep_addr) == 0);
    assert(h.ndb == 1 && h.db[0].addr[0] == 0x43);

    host_storage state = {0};
    for (int i = 0; i < 8; ++i) {
        start_inquiry(&state.host);
        inquiry_status(&state.host, 0x0c);
        int expected = T_INQUIRY_RETRY << (i < 4 ? i : 4);
        assert(state.inquiry_backoff == expected);
        assert(!state.host.inquiring);
        assert(state.inquiry_at == clock_ms + expected);
        clock_ms = state.inquiry_at;
    }
    start_inquiry(&state.host);
    inquiry_status(&state.host, 0);
    assert(state.inquiry_backoff == 0 && state.host.inquiring);

    /* #33 8c008a8: failed *send* has no HCI Command Status, so its own
       failure branch must schedule and cap the retry. */
    state.host.inquiring = 0;
    fake_send_ok = 0;
    for (int i = 0; i < 8; ++i) {
        start_inquiry(&state.host);
        int expected = T_INQUIRY_RETRY << (i < 4 ? i : 4);
        assert(state.inquiry_backoff == expected);
        assert(state.inquiry_at == clock_ms + expected);
        clock_ms = state.inquiry_at;
    }
    fake_send_ok = 1;
    start_inquiry(&state.host);
    inquiry_status(&state.host, 0);
    assert(state.inquiry_backoff == 0);

    /* A failed HCI write produces no Command Status. Retry the same stage
       after a bounded delay and keep the watchdog tied to the connection. */
    link_t link = {.used=1, .connected=1, .pairing=1, .t_conn=42, .handle=7};
    sends = 0; fake_send_ok = 0;
    assert(!classic_security_step(&state.host, &link, 100));
    assert(sends == 1 && last_op == OP_AUTH_REQUESTED && !link.auth_sent && link.t_conn == 42);
    assert(!classic_security_step(&state.host, &link, 101));
    assert(sends == 1);
    fake_send_ok = 1;
    assert(!classic_security_step(&state.host, &link, 600));
    assert(sends == 2 && link.auth_sent);
    link.auth_ok = 1; link.t_auth_ok = 900; fake_send_ok = 0;
    assert(!classic_security_step(&state.host, &link, 900));
    assert(sends == 3 && last_op == OP_SET_ENCRYPTION && !link.enc_sent);
    fake_send_ok = 1;
    assert(!classic_security_step(&state.host, &link, 1400));
    assert(sends == 4 && link.enc_sent);
    link.enc_on = 1;
    assert(classic_security_step(&state.host, &link, 1401));

    link_t quiet = {.used=1, .connected=1, .pairing=1, .t_conn=2000, .handle=11};
    sends = 0;
    assert(!classic_security_step(&state.host, &quiet, 2000) && sends == 1);
    assert(!classic_security_step(&state.host, &quiet, 4999) && sends == 1);
    assert(!classic_security_step(&state.host, &quiet, 5000) && sends == 2);
    assert(!classic_security_step(&state.host, &quiet, 9000) && sends == 2);
    link_t exchanging = {.used=1, .connected=1, .pairing=1, .t_conn=2000, .handle=12};
    assert(!classic_security_step(&state.host, &exchanging, 2000) && sends == 3);
    exchanging.auth_peer_seen = 1;
    assert(!classic_security_step(&state.host, &exchanging, 7000) && sends == 3);
    link_t key_wait = {.used=1, .connected=1, .pairing=1, .t_conn=2000, .handle=13};
    assert(!classic_security_step(&state.host, &key_wait, 2000) && sends == 4);
    key_wait.auth_key_reply_pending = 1;
    assert(!classic_security_step(&state.host, &key_wait, 7000) && sends == 4);
    key_wait.auth_key_reply_pending = 0;
    key_wait.auth_sent_at = 7001;
    assert(!classic_security_step(&state.host, &key_wait, 10000) && sends == 4);
    assert(!classic_security_step(&state.host, &key_wait, 10001) && sends == 5);
    sends = 0;

    link_t saved_ds4 = {.used=1, .connected=1, .fast_security=1, .t_conn=2000, .handle=7};
    assert(!classic_security_step(&state.host, &saved_ds4, 2000));
    assert(saved_ds4.auth_sent && sends == 1 && last_op == OP_AUTH_REQUESTED);
    link_t other = {.used=1, .connected=1, .t_conn=2000, .handle=8};
    assert(!classic_security_step(&state.host, &other, 2000));
    assert(!other.auth_sent && sends == 1);

    state.host.links[0] = (link_t){.used=1, .connected=1, .auth_sent=1, .t_conn=2000};
    state.host.links[1] = (link_t){.used=1, .connected=1, .auth_sent=1};
    state.host.links[2] = (link_t){.used=1, .connected=1, .le=1, .auth_sent=1};
    state.host.links[3] = (link_t){.used=1, .connected=1, .auth_ok=1, .enc_sent=1};
    classic_auth_refused(&state.host, 0x0c);
    assert(state.host.links[0].auth_sent && state.host.links[1].auth_sent);
    state.host.links[1].auth_ok = 1;
    clock_ms = 2001;
    classic_auth_refused(&state.host, 0x0c);
    assert(!state.host.links[0].auth_sent && state.host.links[0].t_conn == 2000);
    assert(state.host.links[0].security_retry_at == 2501);
    assert(state.host.links[2].auth_sent && state.host.links[3].enc_sent);

    link_t *pending = &state.host.links[0];
    *pending = (link_t){.used=1, .pairing=1, .remote_pending=2, .addr={0x45}};
    clock_ms = 3000; sends = 0; fake_send_ok = 0;
    cancel_call_to(&state.host, pending->addr);
    assert(!sends && !pending->cancel_requested);
    pending->remote_pending = 1;
    pending->le = 1;
    cancel_call_to(&state.host, pending->addr);
    assert(!sends && !pending->cancel_requested);
    pending->le = 0;
    cancel_call_to(&state.host, pending->addr);
    assert(sends == 1 && last_op == OP_CREATE_CONNECTION_CANCEL && !pending->cancel_sent);
    assert(pending->cancel_requested);
    pending->create_status_pending = 1;
    assert(outgoing_classic(&state.host) == pending);
    classic_create_status(&state.host, 0);
    classic_create_status(&state.host, 0x0B);
    assert(outgoing_classic(&state.host) == pending && !pending->create_status_pending && frees == 0);
    link_disconnect(&state.host, pending, "no connection");
    assert(sends == 1 && frees == 0 && pending->used);
    clock_ms = 3500; fake_send_ok = 1;
    link_disconnect(&state.host, pending, "no connection");
    assert(sends == 2 && pending->cancel_sent && frees == 0);
    host_diag diagnostics;
    host_diag_get(&state.host, &diagnostics);
    assert(!strcmp(diagnostics.classic_pair_stage, "ending"));
    unsigned char completion[13] = {0x03, 11, 0, 0x46};
    late_classic_completion(&state.host, pending, completion);
    assert(sends == 2 && !pending->connected && pending->remote_pending == 1);
    completion[11] = 1;
    late_classic_completion(&state.host, pending, completion);
    assert(sends == 3 && last_op == OP_DISCONNECT && pending->connected && pending->disconnecting);
    assert(pending->handle == 0x46 && pending->cancel_requested && !pending->remote_pending);
    *pending = (link_t){.used=1, .pairing=1, .remote_pending=1, .create_status_pending=1};
    classic_create_status(&state.host, 0x0B);
    assert(!pending->used && frees == 1 && sends == 3);
    *pending = (link_t){.used=1, .pairing=1, .connected=1};
    host_diag_get(&state.host, &diagnostics);
    assert(!strcmp(diagnostics.classic_pair_stage, "authenticating"));
    pending->ready = 1;
    host_diag_get(&state.host, &diagnostics);
    assert(!diagnostics.classic_pair_stage[0]);

    assert(host_pair(&state.host, 60));
    *pending = (link_t){.used=1, .pairing=1, .connected=1,
        .pair_session=state.pair_session};
    classic_pair_result(&state.host, pending, "authentication_failed", 0x22);
    classic_pair_result(&state.host, pending, "disconnected", 0x08);
    host_diag_get(&state.host, &diagnostics);
    assert(!strcmp(diagnostics.classic_pair_outcome, "authentication_failed"));
    assert(diagnostics.classic_pair_status == 0x22);
    const unsigned previous_search = state.pair_session;
    assert(host_pair(&state.host, 60));
    assert(state.pair_session == previous_search);
    host_diag_get(&state.host, &diagnostics);
    assert(diagnostics.classic_pair_status == 0x22);
    memset(pending, 0, sizeof *pending);
    clock_ms = state.host.pair_until + 1;
    assert(host_pair(&state.host, 60));
    assert(state.pair_session != previous_search);
    *pending = (link_t){.used=1, .pairing=1, .connected=1,
        .pair_session=state.pair_session - 1};
    classic_pair_result(&state.host, pending, "authentication_failed", 0x05);
    host_diag_get(&state.host, &diagnostics);
    assert(!diagnostics.classic_pair_outcome[0]);

    const pad_profile fake_profile = {.parse = parse_test_pad};
    state.qualified = 1;
    state.host.links[0] = (link_t){.used=1, .connected=1, .ready=1, .prof=&fake_profile};
    state.host.ev.on_state_qualified = checked_state;
    state.host.ev.on_report_qualified = checked_raw;
    state.host.ev.on_frame_qualified = checked_frame;
    const uint8_t decoded[] = {3}, rejected[] = {0xff};
    link_input(&state.host, &state.host.links[0], decoded, 1);
    assert(combined_frames == 1 && state_frames == 0 && raw_frames == 0);
    link_input(&state.host, &state.host.links[0], rejected, 1);
    assert(combined_frames == 1 && state_frames == 0 && raw_frames == 1);
    state.host.ev.on_frame_qualified = NULL;
    link_input(&state.host, &state.host.links[0], decoded, 1);
    assert(combined_frames == 1 && state_frames == 1 && raw_frames == 2);

    char file[300], folder[300];
    snprintf(file, sizeof file, "%s/service/bt/controllers.db", work);
    assert(unlink(file) == 0);
    snprintf(folder, sizeof folder, "%s/service/bt", work); assert(rmdir(folder) == 0);
    snprintf(folder, sizeof folder, "%s/service", work); assert(rmdir(folder) == 0);
    assert(rmdir(work) == 0);
    return 0;
}
'''.replace('LAYOUT', layout).replace('FIND', find).replace('STORE', store).replace('FORGET', forget).replace('START', start).replace('SECURITY', security).replace('AUTH_REFUSED', auth_refused).replace('FRAME_DISPATCH', frame_dispatch).replace('LINK_CANCEL', disconnect).replace('LOOKUP', lookup).replace('CANCEL_CALL', cancel_call).replace('CREATE_STATUS', create_status).replace('LATE_COMPLETION', late_completion).replace('HOST_DIAG', diag).replace('HOST_PAIR_BEGIN', pair).replace('STATUS', status)

with tempfile.TemporaryDirectory(prefix='ghostcontrol-tests-') as directory:
    work = Path(directory)
    (work / 'test.c').write_text(harness)
    compiler = shlex.split(os.environ.get('CC', 'cc'))
    subprocess.run(compiler + [
        '-D_DEFAULT_SOURCE', '-std=c11', '-Wall', '-Wextra', '-Werror',
        '-I' + str(root / 'core/src/bt'), str(work / 'test.c'), '-o', str(work / 'test')], check=True)
    subprocess.run([str(work / 'test')], check=True)
print('PASS: bond-store mkdir/write, db_forget success/failure rollback, Classic security retry, atomic input, inquiry reject and backoff')
