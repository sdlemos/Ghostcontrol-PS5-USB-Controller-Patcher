/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "bt/vpad_connection_report.h"

enum {
    GC_BANNER_DETECTED = 1 << 0,
    GC_BANNER_DECODED  = 1 << 1,
    GC_BANNER_TCP      = 1 << 2,
    GC_BANNER_READY    = 1 << 3,
    GC_BANNER_FAILED   = 1 << 4
};

static inline unsigned gc_connection_banner_events(const VpadConnectionCheck *check,
                                                   int decoded, int live, unsigned seen)
{
    if (!check->generation) return 0;
    unsigned events = GC_BANNER_DETECTED;
    if (decoded) events |= GC_BANNER_DECODED;
    if (!strcmp(check->klog, "tcp")) events |= GC_BANNER_TCP;
    if (*check->reason && strcmp(check->reason, "disabled_or_ignored"))
        events |= GC_BANNER_FAILED;
    else if (decoded && live && !strcmp(check->step, "ready"))
        events |= GC_BANNER_READY;
    return events & ~seen;
}

static inline const char *gc_connection_banner_error(const char *reason)
{
    if (!strcmp(reason, "tcp_refused")) return "TCP 3232 recusou a conexão. Confira se o klogsrv está ativo.";
    if (!strcmp(reason, "tcp_timeout")) return "TCP 3232 não respondeu no prazo. Confira o klogsrv.";
    if (!strcmp(reason, "tcp_silent")) return "TCP 3232 aceitou a conexão, mas não enviou logs. Confira o klogsrv e tente novamente.";
    if (!strcmp(reason, "tcp_connect") || !strcmp(reason, "tcp_socket") || !strcmp(reason, "tcp_setup"))
        return "Falha no TCP 3232. Confira o klogsrv em Diagnostics.";
    if (!strcmp(reason, "log_reader_busy"))
        return "/dev/klog ocupado por outro leitor. Confira qual serviço de logs está ativo.";
    if (!strcmp(reason, "log_eof") || !strcmp(reason, "log_read") || !strcmp(reason, "log_pending"))
        return "Falha na leitura do klogsrv. Abra Diagnostics para ver a etapa.";
    if (!strcmp(reason, "no_user") || !strcmp(reason, "slot_user_not_signed_in"))
        return "Usuário do controle indisponível. Entre no perfil atribuído.";
    if (!strcmp(reason, "user_rule_unavailable") || !strcmp(reason, "bind_failed"))
        return "Falha na atribuição ao usuário. Confira o slot em Diagnostics.";
    if (!strcmp(reason, "input_refused"))
        return "O PS5 recusou uma entrada do controle virtual. Confira Diagnostics.";
    return "Falha na validação do controle. Veja a etapa em Diagnostics.";
}
