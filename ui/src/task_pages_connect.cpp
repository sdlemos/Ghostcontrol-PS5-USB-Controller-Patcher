/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "task_screen.hpp"

#include <charconv>

namespace ghostcontrol {
namespace {

// Resolve presentation through the same reader as the command catalog, even
// when a task has no corresponding read-only catalog entry.
std::string reading(const Section &catalog, const TaskRead &read, LiveSource source)
{
    for (const auto &row : catalog.rows)
        if (row.live == source) return read(row);
    Row probe{.label="", .value="", .note="", .state=RowState::live,
              .live=source, .read_only=true};
    return read(probe);
}

bool service_available(TaskPage &page, const ServiceSnapshot::View &view)
{
    if (view.link == ServiceSnapshot::Link::up) return true;
    const bool waiting = view.link == ServiceSnapshot::Link::connecting;
    page.status = waiting ? "Waiting for Ghosttooth API" : "Ghosttooth API offline";
    page.tone = waiting ? TaskTone::busy : TaskTone::warning;
    page.detail = view.detail.empty()
        ? "Open the Ghosttooth API page and select Start Ghosttooth API."
        : view.detail;
    return false;
}

// Keep complete endpoint text; in particular do not pass failure reasons through
// a shortened status label. Decode common JSON string escapes for prose.
std::string text(std::string_view json, std::string_view key)
{
    const auto raw = json_raw_value(json, key);
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') return {};
    const auto value = raw.substr(1, raw.size() - 2);
    std::string out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 == value.size()) { out += value[i]; continue; }
        const char escape = value[++i];
        switch (escape) {
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case '"': case '\\': case '/': out += escape; break;
        default: out += '\\'; out += escape; break;
        }
    }
    return out;
}

bool positive_seconds(std::string_view raw, unsigned long long &seconds)
{
    seconds = 0;
    if (raw.empty()) return false;
    const auto result = std::from_chars(raw.data(), raw.data() + raw.size(), seconds);
    return result.ec == std::errc{} && result.ptr == raw.data() + raw.size() && seconds > 0;
}

} // namespace

TaskPage controllers_task(const Section &catalog, const ServiceSnapshot::View &view,
                          const TaskRead &read)
{
    TaskPage page;
    page.scene = TaskScene::controllers;
    page.eyebrow = "Controllers";
    page.title = "Your controllers";
    page.lead = "Check your connected controllers and saved device settings.";
    page.status = reading(catalog, read, LiveSource::native_pad_available);
    page.detail = "Use Setup to map a new controller. Choose output changes its saved controller type. Game output is unavailable in this build.";
    page.facts.push_back({"App controller", page.status});
    if (view.link == ServiceSnapshot::Link::up) {
        page.facts.push_back({"Detected devices", reading(catalog, read, LiveSource::devices_summary)});
        page.facts.push_back({"Saved controller rules", reading(catalog, read, LiveSource::controller_count)});
        // Physical identities come only from the validated DEVICES parser.
        std::vector<ServiceSnapshot::SetupSource> sources;
        if (ServiceSnapshot::parse_setup_sources(view.devices_json, sources)) {
            page.facts.push_back({"Identified input sources", std::to_string(sources.size())});
            for (const auto &source : sources)
                page.items.push_back({source.label, source.edits_existing ? "Saved profile" : "Physical input source"});
        } else {
            page.facts.push_back({"Identified input sources", "Unavailable"});
        }
        for (const auto &slot : {std::pair{LiveSource::slot1, "Virtual output 1"},
                                std::pair{LiveSource::slot2, "Virtual output 2"},
                                std::pair{LiveSource::slot3, "Virtual output 3"},
                                std::pair{LiveSource::slot4, "Virtual output 4"}})
            page.items.push_back({slot.second, reading(catalog, read, slot.first)});
    }
    task_button(page, catalog, "Refresh devices", "Refresh devices");
    task_button(page, catalog, "Virtual controller type", "Choose output");
    if (json_raw_value(json_raw_value(view.status_json, "capabilities"), "controller_handoff") == "true") {
        const JsonReply options(json_raw_value(view.status_json, "output_options"));
        if (options.is_true("handoff_pending")) {
            page.status = "Applying controller change";
            page.tone = TaskTone::busy;
        } else if (!options.string_field("handoff_error").empty()) {
            page.status = "Controller change failed";
            page.detail = options.string_field("handoff_error");
            page.tone = TaskTone::warning;
        }
        task_button(page, catalog, "Switch controller for player", "Switch player controller");
        task_button(page, catalog, "Set backup controller", "Set backup controller");
    }
    return page;
}

static std::string classic_pair_text(std::string_view bluetooth)
{
    const auto stage = json_value(bluetooth, "classicPairStage");
    if (stage == "connecting") return "Abrindo conexão Bluetooth";
    if (stage == "authenticating") return "Aguardando autenticação";
    if (stage == "encrypting") return "Ativando criptografia";
    if (stage == "identifying") return "Identificando controle";
    if (stage == "opening_hid") return "Abrindo canais de entrada";
    if (stage == "ending") return "Encerrando tentativa anterior";
    return {};
}

static std::string classic_pair_outcome_text(std::string_view bluetooth)
{
    const auto result = json_value(bluetooth, "classicPairOutcome");
    const auto code = json_value(bluetooth, "classicPairHciCode");
    std::string message;
    if (result == "hid_ready") return "Canais de entrada abertos";
    if (result == "auth_timeout" || (result == "authentication_failed" && code == "0x22"))
        message = "Tempo de autenticação esgotado";
    else if (result == "authentication_failed") message = "Falha na autenticação";
    else if (result == "auth_link_lost") message = "Conexão caiu durante a autenticação";
    else if (result == "encrypt_link_lost") message = "Conexão caiu durante a criptografia";
    else if (result == "connect_timeout") message = "Tempo para conectar esgotado";
    else if (result == "connection_failed") message = "O rádio não abriu a conexão";
    else if (result == "hid_link_lost" || result == "setup_timeout")
        message = "A conexão terminou antes de o controle ficar pronto";
    else if (result == "radio_send_failed" || result == "radio_reply_failed")
        message = "O rádio não confirmou o comando de pareamento";
    if (!message.empty() && !code.empty() && code != "0x00") {
        message += " (";
        message += code;
        message += ')';
    }
    return message;
}

TaskPage setup_task(const Section &catalog, const ServiceSnapshot::View &view,
                    const TaskRead &read)
{
    TaskPage page;
    page.scene = TaskScene::setup;
    page.eyebrow = "Compatibility Lab";
    page.title = "Set up your controller";
    page.lead = "Conecte um controle por USB ou Bluetooth para mapear ou testar.";
    /* The four steps are the wizard's real states. Their labels are filled from
     * what the service reports at that moment (the control it is asking for,
     * the draft it already holds), page.step moves only on SETUP_STATUS, and
     * progress stays unmeasured because no producer publishes a step/total. */
    page.steps = {"Choose controller", "Start guided", "Requested input", "Review / save"};
    page.step = 0;
    if (!service_available(page, view)) return page;
    const auto caps = json_raw_value(view.status_json, "capabilities");
    if (json_raw_value(caps, "setup") != "true" ||
        json_raw_value(caps, "device_inventory") != "true") {
        page.status = "Controller setup unavailable";
        page.detail = "The connected Ghosttooth API build does not provide physical controller setup. This is not a missing controller.";
        page.tone = TaskTone::warning;
        return page;
    }
    if (json_raw_value(view.setup_json, "ok") != "true" ||
        (json_raw_value(view.setup_json, "active") != "true" &&
         json_raw_value(view.setup_json, "active") != "false")) {
        page.status = "Waiting for setup";
        page.detail = text(view.setup_json, "error");
        if (page.detail.empty()) page.detail = "The service has not returned a setup status yet.";
        page.tone = TaskTone::warning;
        // Setup is supported but the session state is unknown, so the flow's
        // entry verb stays on the pad: choosing a controller starts a fresh
        // session. The verbs that need a live session stay in Tools because
        // the service would refuse them out of order.
        task_button(page, catalog, "Choose controller", "Choose controller");
        return page;
    }
    const bool active = json_raw_value(view.setup_json, "active") == "true";
    const auto lab = json_raw_value(view.setup_json, "autocompat");
    const bool lab_eligible = json_raw_value(lab, "eligible") == "true";
    if (active && json_raw_value(lab, "open") == "true") {
        const bool current = json_raw_value(lab, "current") == "true";
        const bool all_tested = json_raw_value(lab, "all_tested") == "true";
        const bool game_confirmed = json_raw_value(lab, "confirmed") == "true";
        const auto trial = json_raw_value(lab, "trial");
        const auto target = text(lab, "target");
        page.eyebrow = "AutoCompat";
        page.title = "Teste de mapeamento";
        page.lead = "Use outro controle para navegar. Teste aqui os comandos do controle selecionado.";
        page.steps = {"Verificar comandos", "Testar no PS5", "Salvar ou exportar"};
        const auto buttons = text(lab, "buttons_text");
        page.facts.push_back({"Botões na prévia", buttons.empty() ? "Nenhum" : buttons});
        page.facts.push_back({"Analógicos", text(lab, "axes_text")});
        page.facts.push_back({"Transporte", text(lab, "transport")});
        if (!current) {
            page.status = "A entrada do controle mudou";
            page.detail = text(lab, "message");
            page.tone = TaskTone::warning;
        } else if (!target.empty()) {
            const bool axis = target.rfind("AXIS_", 0) == 0;
            const auto label = target == "CROSS" ? "X" : target;
            const bool pressed = json_raw_value(lab, "pressed") == "true";
            page.status = axis ? "Mova " + label : (pressed ? "Detectado: " : "Pressione ") + label;
            page.detail = axis ? "Comece em repouso, percorra os extremos e solte."
                               : pressed ? "Solte o botão para concluir." : "Solte todos os botões antes de pressionar.";
            page.tone = TaskTone::busy;
            task_button(page, catalog, "Fechar teste", "Fechar teste");
            return page;
        } else if (!all_tested) {
            page.status = "Confirme os comandos do perfil";
            page.detail = "Cada teste verifica uma ação nova. Confira o botão e a soltura na prévia.";
            task_button(page, catalog, "Testar próximo", "Testar próximo");
        } else if (trial == "0") {
            page.step = 1;
            page.status = text(lab, "origin") == "saved" ? "Perfil local encontrado" : "Testes da prévia concluídos";
            page.detail = "Ative o perfil para esta conexão. Abra um jogo e confira os comandos.";
            task_button(page, catalog, "Testar no PS5", "Testar no PS5");
        } else if (!game_confirmed) {
            page.step = 1;
            page.status = trial == "2" ? "Entrada virtual aceita" : "Aguardando entrada virtual";
            page.detail = trial == "2" ? "Confirme depois de verificar todos os comandos em jogo."
                                       : "Solte e pressione um botão. Consulte Diagnóstico se esse estado persistir.";
            if (trial == "2") task_button(page, catalog, "Funcionou no jogo", "Funcionou no jogo");
            task_button(page, catalog, "Desativar perfil de teste", "Reverter");
        } else {
            page.step = 2;
            page.status = "Teste no jogo confirmado";
            page.detail = text(lab, "brand") + " / " + text(lab, "model") + " / " + text(lab, "revision") +
                ". Confira a revisão comercial antes de exportar para o GitHub. A exportação gera um arquivo local.";
            task_button(page, catalog, "Identificar modelo", "Marca, modelo, revisão");
            task_button(page, catalog, "Salvar neste PS5", "Salvar neste PS5");
            task_button(page, catalog, "Exportar para revisão", "Exportar para revisão");
        }
        task_button(page, catalog, "Fechar teste", "Fechar teste");
        return page;
    }
    const auto calibration = json_raw_value(view.setup_json, "calibration");
    const auto calibration_stage = text(calibration, "stage");
    const bool can_calibrate = json_raw_value(calibration, "available") == "true";
    if (active && (calibration_stage == "center" || calibration_stage == "range" ||
                   calibration_stage == "review")) {
        page.stick_calibration = true;
        page.eyebrow = "Stick calibration";
        page.title = "Calibrate your sticks";
        page.lead = "Measure rest drift and full travel, then compare the correction before saving.";
        page.steps = {"Release both sticks", "Measure full travel", "Compare and save"};
        page.detail = text(calibration, "message");
        const auto selected = text(view.setup_json, "path");
        if (!selected.empty()) page.facts.push_back({"Selected controller", selected});
        if (can_calibrate) {
            for (const auto &axis : {TaskFact{"Left X", text(calibration, "lx")},
                                    TaskFact{"Left Y", text(calibration, "ly")},
                                    TaskFact{"Right X", text(calibration, "rx")},
                                    TaskFact{"Right Y", text(calibration, "ry")}}) {
                if (!axis.value.empty()) page.items.push_back({axis.label, axis.value});
            }
        }
        if (calibration_stage == "center") {
            const bool ready = can_calibrate && json_raw_value(calibration, "center_ready") == "true";
            page.status = ready ? "Stick centers measured" : "Release both sticks";
            page.tone = ready ? TaskTone::good : TaskTone::busy;
            if (page.detail.empty()) page.detail = "Let both sticks rest until the readings settle.";
            if (ready) task_button(page, catalog, "Measure stick range", "Measure full travel");
        } else if (calibration_stage == "range") {
            const bool ready = can_calibrate && json_raw_value(calibration, "range_ready") == "true";
            page.step = 1;
            page.status = "Rotate both sticks to their limits";
            page.tone = ready ? TaskTone::good : TaskTone::busy;
            if (page.detail.empty())
                page.detail = "Move each stick all the way around its outer edge. Select Review when you have reached every direction.";
            if (ready) task_button(page, catalog, "Review calibration", "Review calibration");
        } else {
            page.step = 2;
            page.status = "Compare before and after";
            page.tone = TaskTone::good;
            if (page.detail.empty())
                page.detail = "Move the sticks to preview. The measured rest band becomes neutral, and the measured endpoints become full travel.";
            if (can_calibrate && !text(calibration, "review_token").empty())
                task_button(page, catalog, "Save calibration", "Save calibration");
        }
        if (!can_calibrate) {
            page.status = "Calibration unavailable";
            page.tone = TaskTone::warning;
        }
        task_button(page, catalog, "Cancel calibration", "Cancel calibration");
        return page;
    }
    const auto trace = json_raw_value(view.setup_json, "trace_active");
    const bool tracing = trace == "true";
    // Review only draft data actually supplied by SETUP_STATUS. PROFILE_GET
    // is persisted state, not this draft, and must never stand in for it.
    bool mappings_reported = false;
    bool mappings_valid = true;
    std::vector<TaskItem> mappings;
    // What this session is about: the input the service leased and the profile
    // it will write. Every state that has a session shows these two first, so
    // the column reads the same from the first prompt to the save.
    if (active) {
        auto source = text(view.setup_json, "path");
        if (source.empty()) source = text(view.setup_json, "controller_id");
        auto profile = text(view.setup_json, "profile_id");
        if (profile.empty()) profile = text(view.setup_json, "profile");
        page.facts.push_back({"Selected controller", source.empty() ? "Not reported by the service" : source});
        page.facts.push_back({"Save to profile", profile.empty() ? "Not reported by the service" : profile});
        if (tracing)
            page.facts.push_back({"Gravação", "Em andamento · vpad.log"});
        const auto array = json_raw_value(view.setup_json, "mappings");
        mappings_reported = !array.empty();
        if (mappings_reported) {
            mappings_valid = array.size() >= 2 && array.front() == '[' && array.back() == ']';
            std::size_t at = 1;
            while (mappings_valid && at < array.size()) {
                json_detail::skip_space(array, at);
                if (at < array.size() && array[at] == ']') break;
                const auto start = at;
                if (at >= array.size() || array[at] != '{' || !json_detail::value_end(array, at)) {
                    mappings_valid = false; break;
                }
                const auto object = array.substr(start, at - start);
                const auto from = text(object, "source"), to = text(object, "target");
                if (from.empty() || to.empty() || mappings.size() >= 128) { mappings_valid = false; break; }
                mappings.push_back({from, to});
                json_detail::skip_space(array, at);
                if (at < array.size() && array[at] == ',') ++at;
                else if (at >= array.size() || array[at] != ']') mappings_valid = false;
            }
        }
        if (!mappings_reported) page.items.push_back({"Mapping preview unavailable", "This service does not send its draft mappings."});
        else if (!mappings_valid) page.items.push_back({"Mapping preview unavailable", "The service returned an invalid draft preview."});
        else if (mappings.empty()) page.items.push_back({"No mappings to review yet", "Start the guide to learn your controls."});
        else page.items = mappings;
    }
    const auto target_raw = json_raw_value(view.setup_json, "target");
    const auto target = text(view.setup_json, "target");
    // The resident producer sends target names; the older producer sends an
    // integer (-1 means unarmed). Neither SETUP_STATUS producer reports a
    // measured step/total. Do not manufacture a percentage or completion.
    int target_number = -1;
    bool numeric_target = false;
    if (!target_raw.empty()) {
        const auto parsed = std::from_chars(target_raw.data(), target_raw.data() + target_raw.size(), target_number);
        numeric_target = parsed.ec == std::errc{} &&
            parsed.ptr == target_raw.data() + target_raw.size() && target_number >= 0;
    }
    const bool capturing = active && (!target.empty() || numeric_target);
    page.detail = reading(catalog, read, LiveSource::setup_message);
    const auto message = text(view.setup_json, "message");
    if (!message.empty()) page.detail = message;
    // A placeholder dash is not an explanation: every state below supplies the
    // sentence the person needs when the service has nothing to say.
    if (page.detail == "-" || page.detail == "Not reported") page.detail.clear();
    if (!active) {
        std::vector<ServiceSnapshot::SetupSource> sources;
        bool can_edit = false;
        if (ServiceSnapshot::parse_setup_sources(view.devices_json, sources)) {
            for (const auto &source : sources) if (source.edits_existing) can_edit = true;
        }
        page.title = can_edit ? "Editar controle" : "Configurar controle";
        page.status = !sources.empty() ? "Controle pronto para selecionar" : "Aguardando controle";
        const auto detected = reading(catalog, read, LiveSource::devices_summary);
        if (detected != "-" && detected != "Not reported" && !detected.empty())
            page.facts.push_back({"Detected devices", detected});
        const bool wireless = json_raw_value(caps, "bluetooth") == "true";
        auto stage = classic_pair_text(view.bluetooth_json);
        unsigned long long seconds = 0;
        const bool searching = positive_seconds(json_raw_value(view.bluetooth_json, "pairing"), seconds);
        if (sources.empty() && (searching || !stage.empty())) {
            page.status = stage.empty() ? "Buscando controle Bluetooth" : stage;
            page.detail = "O controle aparece na lista depois que o serviço recebe a primeira entrada.";
            page.tone = TaskTone::busy;
        } else if (sources.empty() && wireless) {
            page.detail = "Para um controle sem fio, use Parear Bluetooth. Se já pareou, pressione um botão.";
        } else if (!sources.empty()) {
            page.detail = "Selecione o controle para mapear ou editar os comandos.";
            if (searching || !stage.empty())
                page.facts.push_back({"Pareamento Bluetooth", stage.empty() ? "Buscando controle" : stage});
        } else if (page.detail.empty()) {
            page.detail = "A lista é atualizada quando o serviço recebe entrada de um controle.";
        }
        task_button(page, catalog, "Choose controller", can_edit ? "Editar controle" : "Escolher controle");
        const auto outcome = classic_pair_outcome_text(view.bluetooth_json);
        if (wireless && !outcome.empty()) {
            page.facts.push_back({"Última tentativa Classic", outcome});
            if (sources.empty() && stage.empty() && !searching &&
                json_value(view.bluetooth_json, "classicPairOutcome") != "hid_ready")
                page.tone = TaskTone::warning;
        }
        if (wireless && !searching) task_button(page, catalog, "Parear Bluetooth", "Parear Bluetooth");
        return page;
    }
    if (json_raw_value(view.setup_json, "source_valid") == "false") {
        // The leased input stopped reporting. The draft is still the service's,
        // but no capture can land, so the wizard returns to the chooser rather
        // than promising a prompt that cannot be answered.
        page.status = "Controller source unavailable";
        page.tone = TaskTone::warning;
        if (page.detail.empty())
            page.detail = "The chosen input stopped reporting. Choose the controller again to restart the guide.";
        task_button(page, catalog, "Choose controller", "Choose controller");
        task_button(page, catalog, "Cancel", "Cancel");
        return page;
    }
    if (capturing) {
        page.step = 2;
        page.status = target.empty() ? "Follow the button prompt" : "Press " + target;
        page.tone = TaskTone::busy;
        // The step itself names the control the service is asking for, so the
        // rail and the prompt cannot disagree. What has already been learned is
        // the draft's own list, never a guess at how long the guide is.
        page.steps[2] = target.empty() ? "Follow the prompt" : "Press " + target;
        if (mappings_valid && !mappings.empty())
            page.steps[3] = "Save " + std::to_string(mappings.size()) +
                            (mappings.size() == 1 ? " mapping" : " mappings");
        if (page.detail.empty())
            page.detail = "Press the requested control on your controller. Skip asks the service for the next one.";
        task_button(page, catalog, "Skip", "Skip control");
        task_button(page, catalog, "Cancel", "Cancel");
        if (tracing) task_button(page, catalog, "Parar gravação", "Parar gravação");
    } else {
        // Empty target is also the initial Begin state. It does NOT establish
        // guide completion or a successful save. Keep both choices explicit.
        const bool preview = mappings_reported && mappings_valid && !mappings.empty();
        page.step = preview ? 3 : 1;
        page.status = preview ? "Review your mappings" : "Controller selected";
        page.tone = preview ? TaskTone::good : TaskTone::quiet;
        if (preview) {
            page.steps[3] = "Save " + std::to_string(mappings.size()) +
                            (mappings.size() == 1 ? " mapping" : " mappings");
            if (page.detail.empty())
                page.detail = "Press Square to inspect every draft mapping, then Save writes them to the profile.";
        } else if (page.detail.empty()) {
            page.detail = "Start guided learns each control in turn. Tools also has Learn one button and Learn one stick.";
        }
        if (lab_eligible) {
            const bool offer = json_raw_value(lab, "candidate_available") == "true";
            const bool saved = json_raw_value(lab, "saved_profile_available") == "true";
            if (offer && !saved && !preview) {
                page.status = "Perfil de teste encontrado";
                page.detail = "O formato coincide com o controle conectado. Você pode testar o perfil antes de ativá-lo.";
                task_button(page, catalog, "Importar perfil de teste", "Testar perfil disponível");
            } else if (preview) task_button(page, catalog, "Testar mapeamento", "Testar mapeamento");
            else if (saved) {
                page.status = "Perfil local disponível";
                page.detail = "O mesmo formato HID foi encontrado. Abra o perfil salvo para testar a conexão atual.";
                task_button(page, catalog, "Abrir perfil salvo", "Usar perfil salvo");
            } else task_button(page, catalog, "Importar perfil de teste", "Importar perfil de teste");
            if (json_raw_value(lab, "trial_loaded") == "true")
                task_button(page, catalog, "Desativar perfil de teste", "Reverter");
            else task_button(page, catalog, "Aprender perfil portátil", "Mapear controle");
            if (preview) task_button(page, catalog, "Save", "Save mappings");
            else if (saved && offer) task_button(page, catalog, "Importar perfil de teste", "Testar perfil disponível");
        } else {
            task_button(page, catalog, "Start", "Start guided");
            task_button(page, catalog, "Save", "Save mappings");
        }
        if (can_calibrate) task_button(page, catalog, "Calibrate sticks", "Calibrate sticks");
        else if (!calibration.empty()) {
            const auto why = text(calibration, "message");
            page.detail += why.empty()
                ? " Stick calibration requires an individually identified Bluetooth Classic controller."
                : " " + why;
        }
        task_button(page, catalog, "Cancel", "Cancel");
        if (trace == "true") task_button(page, catalog, "Parar gravação", "Parar gravação");
        if (trace == "false") task_button(page, catalog, "Gravar comandos", "Gravar comandos");
    }
    return page;
}

TaskPage bluetooth_task(const Section &catalog, const ServiceSnapshot::View &view,
                        const TaskRead &read)
{
    TaskPage page;
    page.scene = TaskScene::bluetooth;
    page.eyebrow = "Bluetooth";
    page.title = "Connect over Bluetooth";
    page.lead = "Selecione Parear. No Joy-Con, segure SYNC até os LEDs piscarem. No DualShock 4, segure SHARE + PS até a luz piscar.";
    if (!service_available(page, view)) return page;
    if (json_raw_value(json_raw_value(view.status_json, "capabilities"), "bluetooth") != "true") {
        page.status = "Bluetooth unavailable";
        page.detail = "The connected Ghosttooth API build does not provide Bluetooth. Pairing cannot start on this API build.";
        page.tone = TaskTone::warning;
        return page;
    }
    const auto state = text(view.bluetooth_json, "bluetooth");
    if (json_raw_value(view.bluetooth_json, "ok") != "true" || state.empty()) {
        page.status = "Waiting for the radio";
        page.detail = text(view.bluetooth_json, "error");
        if (page.detail.empty()) page.detail = "The service has not returned the radio status yet.";
        page.tone = TaskTone::warning;
        return page;
    }
    page.detail = text(view.bluetooth_json, "reason");
    page.facts.push_back({"Paired", reading(catalog, read, LiveSource::paired_count)});
    page.facts.push_back({"Connected to Ghostcontrol", reading(catalog, read, LiveSource::connected_count)});
    const auto outcome = classic_pair_outcome_text(view.bluetooth_json);
    if (!outcome.empty()) page.facts.push_back({"Última tentativa Classic", outcome});
    unsigned long long seconds = 0;
    const bool saved_controls = json_raw_value(json_raw_value(view.status_json, "capabilities"),
                                               "bluetooth_saved_controls") == "true";
    if (positive_seconds(json_raw_value(view.bluetooth_json, "pairing"), seconds)) {
        const auto progress = classic_pair_text(view.bluetooth_json);
        page.status = progress.empty() ? "Buscando controle Bluetooth" : progress;
        page.tone = TaskTone::busy;
        page.facts.insert(page.facts.begin(), {"Time remaining", std::to_string(seconds) + " seconds"});
        // Pair stays available either way, so a search that found nothing can
        // be restarted from the pad instead of only from Tools.
        task_button(page, catalog, "Pair", "Pair controller");
    } else if (state == "failed") {
        page.status = "Radio failed";
        page.tone = TaskTone::warning;
        task_button(page, catalog, "Try again", "Retry radio");
    } else if (state == "trying") {
        page.status = "Opening the radio";
        page.tone = TaskTone::busy;
    } else {
        const auto progress = classic_pair_text(view.bluetooth_json);
        page.status = state == "ready" && !progress.empty() ? progress :
            state == "ready" ? "Radio ready" : state == "stopped" ? "Radio off" : state;
        page.tone = state == "ready" ? TaskTone::good : TaskTone::quiet;
        task_button(page, catalog, "Pair", "Pair controller");
    }
    if (!view.bluetooth_paired.empty()) {
        bool any_connected = false;
        for (const auto &device : view.bluetooth_paired) {
            any_connected = any_connected || device.connected;
            std::string details = device.connected ? "Connected" : "Saved";
            if (device.preferred_user_id) details += " · User " + std::to_string(device.preferred_user_id);
            if (!device.preferred_profile_id.empty()) details += " · " + device.preferred_profile_id;
            page.items.push_back({device.label, details});
        }
        if (saved_controls && any_connected) task_button(page, catalog, "Disconnect", "Disconnect");
        if (saved_controls) task_button(page, catalog, "Rename", "Rename");
        task_button(page, catalog, "Forget", "Forget controller");
    }
    return page;
}

} // namespace ghostcontrol
