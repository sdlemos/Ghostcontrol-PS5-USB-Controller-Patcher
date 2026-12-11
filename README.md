<!-- unleashedapi -->
<p align="center">
  <a href="https://unleashedapi.com/?utm_source=github&utm_medium=readme&utm_campaign=stonedmodder&utm_content=Ghostcontrol-PS5-USB-Controller-Patcher">
    <img src="https://raw.githubusercontent.com/StonedModder/unleashedapi/main/assets/banner-slim.png" alt="UnleashedAPI — uncensored OpenAI-compatible AI API. Free to start." width="100%">
  </a><br>
  <a href="https://unleashedapi.com/?utm_source=github&utm_medium=readme&utm_campaign=stonedmodder&utm_content=Ghostcontrol-PS5-USB-Controller-Patcher"><strong>UnleashedAPI</strong></a> — uncensored OpenAI-compatible models. Free to start, no prompt logging.
</p>

# Ghostcontrol

## Toolbox 2.4.0

O **Compatibility Lab** guia o mapeamento, testa botões e eixos na Toolbox e permite validar a saída em jogo. É possível salvar, reverter e compartilhar perfis USB HID e Bluetooth Classic HID de formato compatível. Abra **Bluetooth** ou **Compatibility Lab** para acompanhar a etapa e o resultado do pareamento.

- [Aplicativo completo para PS5](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.4.0/Ghostcontrol-Toolbox-2.4.0-PPSA62838.zip)
- [GhosttoothAPI.elf avulso](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.4.0/GhosttoothAPI.elf)
- [Notas, código-fonte e SHA-256](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/tag/v2.4.0)

O ZIP completo inclui a Toolbox e o serviço da mesma revisão. Depois de atualizar, use **Ghosttooth API → Restart Ghosttooth API** e confira as duas versões em **About**. Consulte o [guia de perfis](docs/AUTOCOMPAT.md) e o [roteiro de testes comunitários](docs/TESTE-COMUNITARIO.md). O pareamento do Joy-Con esquerdo ainda precisa ser confirmado no PS5.

## Toolbox 2.3.0

A Toolbox 2.3.0 do fork `sdlemos` mantém o título `PPSA62838`. Extraia essa pasta do ZIP para o diretório de aplicativos homebrew do console. O ZIP já inclui o serviço. Use o ELF avulso se preferir iniciar o mesmo serviço separadamente.

- [Aplicativo completo para PS5](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.3.0/Ghostcontrol-Toolbox-2.3.0-PPSA62838.zip)
- [GhosttoothAPI.elf avulso](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.3.0/GhosttoothAPI.elf)
- [Notas da versão e SHA-256](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/tag/v2.3.0)

Em **Controllers**, escolha **Switch controller for player** para selecionar o controle atual e um substituto já conectado. **Set backup controller** reserva um segundo controle para assumir a mesma saída virtual se o primeiro desconectar. A troca zera os comandos da fonte anterior antes de usar os do substituto. Selecione explicitamente a fonte de entrada quando usar USB e Bluetooth.

Em **Bluetooth**, carregue o serviço e ligue um controle já pareado pelo botão PS. Use **Disconnect** para encerrar o vínculo ativo mantendo o pareamento e **Forget** para apagar o pareamento. A lista também aceita apelido, usuário e perfil por controle. O usuário preferido precisa estar conectado ao PS5. **Turn off** guarda a escolha de deixar o rádio desligado.

Em **Setup**, a calibração de analógicos usa um controle Bluetooth Classic com identidade individual verificada. Deixe os analógicos soltos na primeira etapa, percorra o curso dos dois na segunda e compare os quatro eixos antes de salvar. A faixa de repouso vira a zona morta de cada eixo, e os extremos medidos definem o curso. A calibração fica ligada ao controle que você mediu.

Em **Ghosttooth API → Tools**, **Pause virtual output for title** aceita o ID exato do jogo ou emulador. Enquanto o serviço observar esse título em execução, a saída virtual fica neutra. Os vínculos Bluetooth, a leitura física e o diagnóstico continuam ativos. Use **Remove title output pause** para retirar a regra.

Em **Diagnostics**, **Export support report** salva o relatório em `/data/ghostcontrol-app-service/exports/ghostcontrol-diagnostics.txt`. Ele inclui versão e revisão, modelos USB/Bluetooth pelos IDs de produto, situação do TCP 3232 e do rádio, além da etapa de falha. O relatório exclui dados de pareamento, identificadores de conta e comandos brutos.

Depois de atualizar a partir da 2.2.8, reinicie o Ghosttooth API para carregar o serviço da mesma versão da Toolbox.

## Toolbox 2.2.8

A Toolbox 2.2.8 do fork `sdlemos` mantém o título `PPSA62838`. Extraia a pasta `PPSA62838` do ZIP para o diretório de aplicativos homebrew do console. O ZIP já inclui o serviço. O ELF avulso serve para quem prefere iniciar o mesmo serviço pelo carregador de ELF.

- [Aplicativo completo para PS5](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.2.8/Ghostcontrol-Toolbox-2.2.8-PPSA62838.zip)
- [GhosttoothAPI.elf avulso](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.2.8/GhosttoothAPI.elf)
- [Notas da versão e hashes SHA-256](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/tag/v2.2.8)

A Toolbox 2.2.6 consulta apenas o projeto original. Para atualizar a partir dela, use o ZIP da versão atual no topo deste README.

Em **Updates**, escolha **Verificar atualizações**. A Toolbox compara os canais `sdlemos` e `StonedModder`, mostra o resultado de cada consulta e destaca a versão mais recente elegível. Em **Baixar atualização**, escolha a origem. Só versões posteriores à instalada podem ser baixadas. O instalador confere a origem, o tamanho, o SHA-256, o título e a versão do pacote escolhido. Use a Toolbox e o `GhosttoothAPI.elf` da mesma versão para habilitar os dois canais.

Abra **Diagnostics → Etapas da conexão** para acompanhar cada slot, do primeiro relatório decodificado à primeira entrada aceita pelo controle virtual. A primeira falha da conexão fica registrada mesmo quando uma nova tentativa segura consegue avançar. No assistente, selecione o controle e use **Gravar comandos** para registrar até 30 segundos em `/data/ghostcontrol-app-service/vpad.log`. Use **Parar gravação** para encerrar antes.

A captura reúne amostras do relatório bruto, do último estado decodificado e da saída virtual mais recente. A idade da saída ajuda a distinguir um envio anterior de um comando que acabou de chegar.

A Toolbox também envia avisos nativos ao sistema do PS5. A abertura indica o estado inicial da porta TCP 3232. Ao conectar um controle, os avisos mostram a detecção, a decodificação, a abertura da fonte TCP e a primeira entrada aceita. Falhas indicam a etapa observada. Uma conexão TCP recusada ou silenciosa, por si só, não identifica um processo concorrente.

Para indicar um usuário por slot virtual, crie `/data/ghosttooth/bind_user_1` até `/data/ghosttooth/bind_user_4` conforme os números exibidos na Toolbox. Cada arquivo aceita o ID hexadecimal do usuário ou `other` para selecionar outro usuário conectado. Com um usuário explícito indisponível, o slot aguarda antes de criar o controle virtual. Slots sem arquivo próprio usam a configuração global existente em `/data/ghosttooth/bind_user`.

O Xbox One `045e:02dd` tem regressão USB GIP simulada em PC. O teste anterior no PS5 confirmou a conexão de um DS3 por USB e os avisos nativos. As combinações com múltiplos jogadores, a atualização no console e o Xbox One ainda precisam de teste físico. Consulte a [matriz de compatibilidade](Supported_controllers.md#ghostcontrol-toolbox) e as [notas de teste](CHANGELOG.md#228).

### Histórico da Toolbox 2.2.6

A Toolbox 2.2.6 do fork `sdlemos` integra as correções da V19.6 sobre a base oficial 2.2.5-beta. O aplicativo mantém o título `PPSA62838`.

- [Aplicativo completo para PS5](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.2.6/Ghostcontrol-Toolbox-2.2.6-PPSA62838.zip) — extraia a pasta `PPSA62838` para o diretório de aplicativos homebrew do console. O ZIP inclui o serviço usado pela Toolbox.
- [GhosttoothAPI.elf avulso](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/download/v2.2.6/GhosttoothAPI.elf) — use no carregador de ELF se preferir iniciar o serviço separadamente.
- [Lançamento 2.2.6 e hashes SHA-256](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/tag/v2.2.6)

### Principais correções

| Área | O que mudou |
| --- | --- |
| Guitar Hero 5 | O receptor USB `12BA:0100` tem mapa próprio para trastes, strum e whammy. A identificação do controle virtual confirma o evento `DEVICE_ADDED` e a primeira entrada aceita. |
| DS3, DS4 e USB | O fallback do DS3 usa o descritor HID para escolher o mapa. O assistente aceita relatórios maiores. A detecção USB e o ciclo de conexão foram corrigidos. |
| Bluetooth | Recuperação da sessão do rádio, validação do tamanho das transferências HCI e ajustes de busca Classic e LE. A Toolbox orienta o pareamento e conta os slots virtuais. |
| Wii Remote e Nunchuk | O `057E:0306` alterna entre mapa deitado sem acessório e mapa vertical com Nunchuk. A extensão fornece o analógico esquerdo, C → L1 e Z → L2. A retirada libera esses comandos. |
| PS2 USB | O Twin USB `0810:0001` usa a porta 1 pelo perfil HID. O teste no PS5 confirmou entrada no controle virtual e cerca de 115 segundos em `READY`. |

O mapa Wii desta versão cobre botões e eixos. A validação física da Toolbox 2.2.6 e do mapa Wii no emulador ainda está pendente.

[Histórico desde a 2.2.5-beta](docs/V19.6-ALTERACOES.md) · [Inventário de fontes](docs/V19.6-INVENTARIO.md) · [Mapas completos de PS2 e Wii](docs/V19.6-PS2-WII-NUNCHUK.md)

<p align="center">
  <img src="media/brand/icon0.png" alt="App icon" width="140" />
</p>

**Ghostcontrol** lets you use third-party USB and Bluetooth controllers on a jailbroken PS5. A resident controller service owns the hardware; a native home-screen app — **Ghostcontrol Toolbox** — is the GUI. Nothing here patches ShellUI, decrypts system bundles, or depends on firmware offset tables.

| | |
|---|---|
| Versão publicada do fork | **2.3.0** — [Release](https://github.com/sdlemos/Ghostcontrol-PS5-USB-Controller-Patcher/releases/tag/v2.3.0) |
| Upstream reference | **2.2.5-beta** — native Toolbox title (PPSA62838 lineage) |
| Layout | `core/` service · `ui/` homebrew app · `GhosttoothAPI/` companion ELF |
| Private dev tree | [`ghostcontrol-toolbox-2.0`](https://github.com/StonedModder/ghostcontrol-toolbox-2.0) (this repo is the clean product mirror) |

### Support the project

If Ghostcontrol helps you, tips keep development going:

<p align="center">
  <a href="https://discord.com/invite/kcgQPxhde"><img src="media/brand/qr/discord.png" alt="Discord QR" width="120" /></a>
  &nbsp;&nbsp;&nbsp;
  <img src="media/brand/qr/btc.png" alt="Bitcoin QR" width="120" />
  &nbsp;&nbsp;&nbsp;
  <a href="https://www.patreon.com/c/u4772250"><img src="media/brand/qr/patreon.png" alt="Patreon QR" width="120" /></a>
  &nbsp;&nbsp;&nbsp;
  <img src="media/brand/qr/lightning.png" alt="Lightning QR" width="120" />
</p>

<p align="center">

| | |
|---|---|
| **Discord** | [discord.com/invite/kcgQPxhde](https://discord.com/invite/kcgQPxhde) |
| **Bitcoin** | `bc1qa9zfgnccajsw8vg7k287qz5a7apf8pefj5jjx5` |
| **Patreon** | [patreon.com/c/u4772250](https://www.patreon.com/c/u4772250) |
| **Lightning** | Scan the Lightning QR above (same tip jar as in the app) |

</p>

<p align="center">
  <img src="media/screenshots/01-beta-disclaimer.png" alt="Beta disclaimer on launch" width="720" />
</p>

*Beta builds show a one-time launch notice; **Don’t show again** saves the preference.*

<p align="center">
  <img src="media/screenshots/02-controllers.png" alt="Controllers" width="720" />
</p>

---

## Features

| Area | What you get |
|---|---|
| **Controllers & USB** | Third-party USB pads → virtual DualSense, XInput/DInput, per-device rules, slot assignment |
| **Profiles** | Create / edit / rename / import / export mapping profiles |
| **Guided setup** | Learn an unknown pad control-by-control with live capture |
| **Lights & rumble** | DualSense lightbar FX (solid, breathe, rainbow, strobe…) and motor test |
| **Bluetooth** | Classic + LE gamepads, pair / forget / retry |
| **Service** | Start / stop / restart companion, autostart, diagnostics, log tail |
| **GhostPad** | Optional network pad input for remote / ESP bridges |
| **About / Donate** | Credits, support links, Discord / BTC / Patreon QR codes |

Full source inventory: [`FEATURES.md`](FEATURES.md). User guides: [`docs/wiki/`](docs/wiki/).

<p align="center">
  <img src="media/screenshots/03-profiles.png" width="340" alt="Profiles" />
  <img src="media/screenshots/04-guided-setup.png" width="340" alt="Guided setup" />
</p>
<p align="center">
  <img src="media/screenshots/05-lights-rumble.png" width="340" alt="Lights and rumble" />
  <img src="media/screenshots/06-bluetooth.png" width="340" alt="Bluetooth" />
</p>
<p align="center">
  <img src="media/screenshots/07-service.png" width="340" alt="Service" />
  <img src="media/screenshots/08-diagnostics.png" width="340" alt="Diagnostics" />
</p>
<p align="center">
  <img src="media/screenshots/09-about.png" width="340" alt="About" />
  <img src="media/screenshots/10-donate.png" width="340" alt="Donate" />
</p>

---

## How it works

```
USB / BT controller ──► GhosttoothAPI (resident service, ELF loader :9021)
                              │  GC1 IPC (local only)
                              ▼
                    Ghostcontrol Toolbox (native title under /data/homebrew)
```

1. Load **GhosttoothAPI.elf** on the ELF loader (port **9021**).
2. Install and open the **Ghostcontrol Toolbox** home-screen title.
3. Start the service from the **Service** page if it is not already running.
4. Plug in your controller, assign the virtual DualSense when the PS5 asks, and play.

The app never injects into ShellUI. It is a normal homebrew title with ordinary pad, user-service, and network APIs. IPC is local-only (loopback / console address).

---

## Requirements

- Jailbroken PS5 with an ELF loader (tested through current 13.x beta line)
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)
- UI kit + native deps fetched by `tools/fetch-deps.sh` (pinned in `tools/deps.lock`)
- A DualSense (or another pad the Toolbox can drive) for the menus while you configure a custom controller

Controller compatibility (Toolbox and legacy Manba USB patch) is documented in [`Supported_controllers.md`](Supported_controllers.md). For adding devices, see [`othercontrollersGuide.md`](othercontrollersGuide.md).

---

## Build

```sh
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk

# Companion used by the 2.2.8 package
make -C GhosttoothAPI VARIANT=gh5-mapped

# Native Toolbox title (packages the companion into the app assets)
make -C ui deps
make -C ui app \
  GHOSTTOOTH_ELF="$PWD/GhosttoothAPI/GhosttoothAPI-gh5-mapped.elf" \
  GHOSTTOOTH_NOTICES="$PWD/docs/release-notices/ps5-homebrew-ui-NOTICES.md"
```

Outputs:

- `GhosttoothAPI/GhosttoothAPI-gh5-mapped.elf` — serviço da 2.2.8, distribuído como `GhosttoothAPI.elf`
- `ui` build root / dist title folder + ZIP (kit-generated under the configured `GC_BUILD_ROOT`)

Para a suíte de host (`make test`), instale o compilador C/C++, o Python 3, o `pkg-config` e os cabeçalhos de desenvolvimento do json-c (`libjson-c-dev` no Debian e Ubuntu). Execute `make -C ui test` para rodar os testes públicos da Toolbox.

Deploy helpers: `tools/deploy-app.py`, `tools/deploy-core.py`. Set `PS5_HOST` to your console.

---

## Repository layout

```
core/            Controller service sources (USB, BT, profiles, IPC, FX, …)
ui/              Native Toolbox app (screens, assets, sce_sys art)
GhosttoothAPI/   Companion ELF build (links core/src)
tools/           Fetch deps, compose kit, title id, deploy, XMB art
docs/wiki/       End-user guides
docs/            Architecture notes used by the product
media/           README brand art + console screenshots
FEATURES.md      Capability → source map
```

This tree is the **clean product source**. Development noise (host test suites, audit dumps, session progress logs, wire scripts) lives only in the private toolbox workspace and is not mirrored here.

---

## From 1.x

Earlier releases in this repository were the single-payload USB→VDI line (`ghost-control-ps5.elf` / `payload/`). That approach is superseded by the 2.0 native app + companion design:

- No ShellUI module injection
- No HomeUI / Settings bundle patching
- No per-firmware offset tables
- Home-screen title + local GC1 IPC instead of an XMB overlay

Historical research notes such as `ProControllerResearch.md` remain under `docs/` where still useful.

---

## Docs

| Doc | Topic |
|---|---|
| [Getting Started](docs/wiki/Getting-Started.md) | Install, launch, first controller |
| [Guided Controller Setup](docs/wiki/Guided-Controller-Setup.md) | Learn a new pad |
| [Profile Sharing](docs/wiki/Profile-Sharing-and-Import.md) | Import / export INI profiles |
| [DualSense Tools](docs/wiki/DualSense-Tools.md) | Lightbar, rumble, motion |
| [Toolbox Reference](docs/wiki/Toolbox-Reference.md) | Every page |
| [Troubleshooting](docs/wiki/Troubleshooting-and-Logs.md) | Logs and recovery |
| [GhostPad API](docs/GHOSTPAD-API.md) | Network pad protocol |

---

## Support

Tips keep the project moving — same destinations as the in-app Donate page:

- **Discord:** [https://discord.com/invite/kcgQPxhde](https://discord.com/invite/kcgQPxhde)
- **Bitcoin:** `bc1qa9zfgnccajsw8vg7k287qz5a7apf8pefj5jjx5`
- **Patreon:** [https://www.patreon.com/c/u4772250](https://www.patreon.com/c/u4772250)
- **QR codes:** `media/brand/qr/` (Discord, BTC, Patreon, Lightning)

---

## License

GPL-3.0-or-later for Ghostcontrol project sources unless a file says otherwise.

Third-party terms: fonts under `ui/assets/fonts/*-LICENSE.txt`, UI kit and SDK notices under `docs/release-notices/`. Preserve SPDX headers and dependency licenses; this README is not a relicense.
