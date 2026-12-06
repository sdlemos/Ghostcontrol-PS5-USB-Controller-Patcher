/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "json_reply.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ghostcontrol {

constexpr int connection_slot_count = 4;

struct ConnectionCheck {
    int slot = 0;
    uint64_t generation = 0;
    bool decoded = false;
    std::string transport, klog, step, reason, code, bound_user;
    std::string first_step, first_reason, first_code, first_elapsed;

    std::string label() const {
        return std::string(transport == "usb" ? "USB" : "Bluetooth") +
               " · Slot " + std::to_string(slot + 1);
    }

    static std::string failure_text(std::string_view reason, std::string_view code) {
        const std::pair<std::string_view, const char *> failures[] = {
            {"tcp_refused", "Conexão recusada na porta 3232. Confira se o klogsrv está ativo no PS5."},
            {"tcp_timeout", "O klogsrv não respondeu na porta 3232 dentro do prazo."},
            {"tcp_socket", "Falha ao abrir o socket do klogsrv."},
            {"tcp_connect", "Falha ao conectar ao klogsrv na porta 3232."},
            {"tcp_setup", "O socket do klogsrv conectou, mas falhou na configuração."},
            {"tcp_silent", "O klogsrv conectou, mas ficou sem dados durante a identificação."},
            {"log_eof", "O fluxo de logs foi encerrado durante a verificação."},
            {"log_read", "Erro ao ler o fluxo de logs."},
            {"log_pending", "O fluxo de logs ficou incompleto."},
            {"log_source_busy", "O leitor de logs do serviço está ocupado."},
            {"log_marker_invalid", "A configuração do leitor direto de log é inválida ou inacessível."},
            {"log_reader_busy", "Outro leitor está usando /dev/klog. O processo não foi identificado."},
            {"log_device_open", "Falha ao abrir o leitor direto de log."},
            {"no_user", "Entre com um usuário no PS5 para atribuir o controle."},
            {"user_rule_unavailable", "Confira o arquivo de atribuição deste slot."},
            {"slot_user_not_signed_in", "O usuário configurado para este slot não está disponível."},
            {"backend_unavailable", "O serviço de controle virtual não está disponível."},
            {"disabled_or_ignored", "A configuração deste controle desativou a saída virtual."},
            {"identity_collision", "A identidade do controle coincide com outra conexão."},
            {"profile_association_unavailable", "O perfil associado ao controle está indisponível."},
            {"output_retirement_pending", "A saída anterior do controle ainda está sendo encerrada."},
            {"instance_policy_quarantined", "A configuração do controle precisa ser verificada."},
            {"event_missing", "A criação foi solicitada, mas o evento DEVICE_ADDED não chegou."},
            {"match_missing", "O evento chegou, mas não foi possível identificar o controle virtual."},
            {"match_ambiguous", "Mais de um controle virtual correspondeu à tentativa."},
            {"bind_failed", "Falha ao atribuir o controle virtual ao usuário."},
            {"input_refused", "O PS5 recusou a entrada do controle virtual."},
        };
        for (const auto &[key, message] : failures) {
            if (reason == key)
                return std::string(message) + (code.empty() || code == "0" ? "" : " Código " + std::string(code) + ".");
        }
        return "Falha na verificação do controle virtual.";
    }

    std::string detail() const {
        if (!reason.empty()) return failure_text(reason, code);
        if (step == "ready") return "Primeiro relatório aceito pelo controle virtual.";
        if (step == "bound") return "Atribuído ao usuário. Aguardando entrada aceita.";
        if (step == "add") return "Criação solicitada. Aguardando DEVICE_ADDED.";
        if (step == "preflight") return "Leitor de logs conectado. Verificando o fluxo.";
        if (step == "queued") return "Aguardando verificação dos logs do PS5.";
        return decoded ? "Relatório decodificado. Aguardando controle virtual."
                       : "Controle detectado. Aguardando relatório válido.";
    }

    std::string alert() const {
        if (reason == "disabled_or_ignored") return {};
        if (!reason.empty()) return label() + " — " + detail();
        if (step == "ready" && decoded) return label() + " — controle mapeado e funcionando.";
        return {};
    }

    std::vector<std::string> milestones() const {
        const bool added = step == "add" || step == "identified" ||
                           step == "bound" || step == "ready";
        const bool identified = step == "identified" || step == "bound" || step == "ready";
        const bool bound = step == "bound" || step == "ready";
        std::vector<std::string> result = {
            "Conexão física · OK (" + label() + ")",
            std::string("Relatório decodificado · ") + (decoded ? "OK" : "Aguardando"),
            "Fonte dos logs · " + (klog == "tcp" ? std::string("TCP 3232 conectado")
                 : klog == "device" ? std::string("/dev/klog aberto")
                 : step == "klog_open" && !reason.empty() ? std::string("Falha") : std::string("Aguardando")),
            std::string("AddDevice · ") + (added ? "Solicitado" : "Aguardando"),
            std::string("DEVICE_ADDED confirmado · ") + (identified ? "OK" : "Aguardando"),
            std::string("Atribuição ao usuário · ") + (!bound_user.empty() ? "OK (usuário " + bound_user + ")" :
                bound ? "OK" : reason == "bind_failed" ? "Falha" : "Aguardando"),
            std::string("InsertData · ") + (step == "ready" ? "OK" : reason == "input_refused" ? "Falha" : "Aguardando"),
            detail()
        };
        if (!first_reason.empty()) {
            std::string title = "Primeira falha";
            if (!first_step.empty()) title += " · " + first_step;
            if (!first_elapsed.empty()) title += " · " + first_elapsed + " ms";
            result.push_back(std::move(title));
            result.push_back(failure_text(first_reason, first_code));
        }
        return result;
    }
};

struct ConnectionChecks {
    bool available = false;
    std::string boot;
    std::string startup_tcp, startup_tcp_errno;
    std::vector<ConnectionCheck> slots;

    std::string startup_message() const {
        if (startup_tcp == "connected") return "TCP 3232 na abertura · conectado";
        if (startup_tcp == "failed") return "TCP 3232 na abertura · falha (errno " + startup_tcp_errno + ")";
        return "TCP 3232 na abertura · aguardando verificação";
    }
};

inline ConnectionChecks parse_connection_checks(const std::string &status) {
    ConnectionChecks result;
    const JsonReply reply(status);
    const JsonReply checks(reply.raw("connection_checks"));
    if (!reply.success() || !checks.valid) return result;

    result.available = true;
    result.boot = reply.raw("boot");
    result.startup_tcp = checks.string_field("startup_tcp");
    result.startup_tcp_errno = checks.raw("startup_tcp_errno");
    for (int slot = 0; slot < connection_slot_count; ++slot) {
        const JsonReply report(checks.raw(std::to_string(slot)));
        if (!report.valid) continue;
        ConnectionCheck check;
        check.slot = slot;
        const auto generation = report.raw("generation");
        if (generation.empty()) continue;
        const auto parsed = std::from_chars(generation.data(), generation.data() + generation.size(), check.generation);
        if (parsed.ec != std::errc() || parsed.ptr != generation.data() + generation.size() || !check.generation) continue;
        check.transport = report.string_field("transport");
        if (check.transport != "usb" && check.transport != "bluetooth") continue;
        check.decoded = report.is_true("decoded");
        check.klog = report.string_field("klog");
        check.step = report.string_field("step");
        check.reason = report.string_field("reason");
        check.code = report.raw("code");
        const auto user = report.raw("bound_user");
        unsigned user_id = 0;
        if (!user.empty()) {
            const auto parsed_user = std::from_chars(user.data(), user.data() + user.size(), user_id);
            if (parsed_user.ec == std::errc() && parsed_user.ptr == user.data() + user.size() && user_id) {
                char hex[8];
                const auto written = std::to_chars(hex, hex + sizeof hex, user_id, 16);
                if (written.ec == std::errc()) check.bound_user = "0x" + std::string(hex, written.ptr);
            }
        }
        const JsonReply first(report.raw("first_failure"));
        if (first.valid) {
            check.first_step = first.string_field("step");
            check.first_reason = first.string_field("reason");
            check.first_code = first.raw("code");
            check.first_elapsed = first.raw("elapsed_ms");
        }
        result.slots.push_back(std::move(check));
    }
    return result;
}

class ConnectionAlerts {
    struct Notice { uint64_t generation = 0; std::string outcome; };
    std::array<Notice, connection_slot_count> seen_{};
    std::string boot_;
    bool startup_reported_ = false;
public:
    std::string observe(const ConnectionChecks &checks) {
        if (!checks.available) return {};
        if (checks.boot != boot_) {
            seen_ = {};
            boot_ = checks.boot;
            startup_reported_ = false;
        }
        std::string message;
        unsigned others = 0;
        for (const auto &check : checks.slots) {
            const auto alert = check.alert();
            if (alert.empty()) continue;
            auto &last = seen_[check.slot];
            const auto outcome = check.reason.empty() ? check.step : check.reason;
            if (last.generation == check.generation && last.outcome == outcome) continue;
            last = {check.generation, outcome};
            if (message.empty()) message = alert;
            else ++others;
        }
        if (others) message += " Veja os outros controles em Diagnóstico.";
        if (checks.startup_tcp == "failed" && !startup_reported_) {
            startup_reported_ = true;
            if (message.empty() && checks.slots.empty())
                message = checks.startup_message() + ". Confira se o klogsrv está ativo no PS5.";
        }
        return message;
    }
};

} // namespace ghostcontrol
