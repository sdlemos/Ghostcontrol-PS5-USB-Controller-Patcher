#include "profiles.h"
#include <assert.h>
#include <string.h>

static void identify_extension(const pad_profile *remote, void *ctx, pad_state *state,
                               const pad_output *out, uint8_t *command, long now, int nunchuk)
{
    const uint8_t attached[] = {0x20, 0, 0, 0x02, 0, 0, 0};
    const uint8_t write_ok[] = {0x22, 0, 0, 0x16, 0};
    const uint8_t id[] = {0x21, 0, 0, 0x50, 0, 0xfa, 0, 0, 0xa4, 0x20,
                          nunchuk ? 0 : 1, nunchuk ? 0 : 1};
    assert(remote->parse(ctx, attached, sizeof attached, state) == PARSE_OK);
    assert(remote->poll_report(ctx, out, command, 64, now) == 22);
    assert(command[0] == 0x16 && command[2] == 0xa4 && command[4] == 0xf0 && command[6] == 0x55);
    assert(remote->poll_report(ctx, out, command, 64, now + 100) == 0);
    assert(remote->parse(ctx, write_ok, sizeof write_ok, state) == PARSE_NONE);
    assert(remote->poll_report(ctx, out, command, 64, now + 120) == 22);
    assert(command[0] == 0x16 && command[4] == 0xfb && command[6] == 0);
    assert(remote->parse(ctx, write_ok, sizeof write_ok, state) == PARSE_NONE);
    assert(remote->poll_report(ctx, out, command, 64, now + 140) == 7);
    assert(command[0] == 0x17 && command[2] == 0xa4 && command[4] == 0xfa && command[6] == 6);
    assert(remote->parse(ctx, id, sizeof id, state) == PARSE_NONE);
    assert(remote->poll_report(ctx, out, command, 64, now + 160) == 3);
    assert(command[0] == 0x12 && command[2] == (nunchuk ? 0x34 : 0x30));
}

int main(void)
{
    const pad_profile *remote = profile_find(0x057e, 0x0306);
    assert(remote);
    union { uint64_t align; uint8_t bytes[PROFILE_CTX_MAX]; } ctx = {0};
    pad_state state = {0};
    const uint8_t simple[] = {0x30, 0x08, 0x04};
    assert(remote->parse(ctx.bytes, simple, sizeof simple, &state) != PARSE_NONE);
    assert(state.buttons == (PAD_LEFT | PAD_TRIANGLE));
    assert(state.lx == 128 && state.ly == 128);

    const pad_output out = {0};
    uint8_t command[64];
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 0) == 2);
    assert(command[0] == 0x11);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 59) == 0);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 60) == 2);
    assert(command[0] == 0x15);
    const uint8_t detached[] = {0x20, 0, 0, 0, 0, 0, 0};
    assert(remote->parse(ctx.bytes, detached, sizeof detached, &state) == PARSE_OK);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 80) == 3);
    assert(command[0] == 0x12 && command[2] == 0x30);
    const uint8_t simultaneous[] = {0x30, 0x10, 0x8b};
    assert(remote->parse(ctx.bytes, simultaneous, sizeof simultaneous, &state) == PARSE_OK);
    assert(state.buttons == (PAD_OPTIONS | PAD_PS | PAD_CIRCLE | PAD_CROSS | PAD_SQUARE));
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 1000) == 0);

    identify_extension(remote, ctx.bytes, &state, &out, command, 1200, 1);
    uint8_t accessory[22] = {0x34, 0x08, 0x0c, 240, 230, 0, 0, 0, 0};
    assert(remote->parse(ctx.bytes, accessory, sizeof accessory, &state) == PARSE_OK);
    assert(state.buttons == (PAD_UP | PAD_CROSS | PAD_CIRCLE | PAD_L1 | PAD_L2));
    assert(state.lx == 255 && state.ly == 0 && state.l2 == 255);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 2400) == 0);

    accessory[0] = 0x32; accessory[3] = 35; accessory[4] = 30; accessory[8] = 3;
    assert(remote->parse(ctx.bytes, accessory, 11, &state) == PARSE_OK);
    assert(state.lx < 10 && state.ly == 255 && state.l2 == 0);
    assert(!(state.buttons & (PAD_L1 | PAD_L2)));
    assert(remote->parse(ctx.bytes, accessory, 8, &state) == PARSE_NONE);

    assert(remote->parse(ctx.bytes, detached, sizeof detached, &state) == PARSE_OK);
    assert(state.buttons == 0 && state.lx == 128 && state.ly == 128 && state.l2 == 0);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 2600) == 3);
    assert(command[2] == 0x30);
    identify_extension(remote, ctx.bytes, &state, &out, command, 2800, 0);
    assert(remote->parse(ctx.bytes, accessory, 11, &state) == PARSE_OK);
    assert(state.lx == 128 && state.ly == 128 && !(state.buttons & (PAD_L1 | PAD_L2)));

    memset(&ctx, 0, sizeof ctx);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 0) == 2);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 60) == 2);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 810) == 2);
    assert(remote->poll_report(ctx.bytes, &out, command, sizeof command, 1560) == 3);
    assert(command[0] == 0x12 && command[2] == 0x30);

    const pad_profile *pro = profile_find(0x057e, 0x0330);
    assert(pro && pro != remote && pro->init_report && !pro->poll_report);
    assert(pro->init_report(ctx.bytes, 3, &out, command, sizeof command) == 3);
    assert(command[0] == 0x12 && command[2] == 0x34);
    return 0;
}
