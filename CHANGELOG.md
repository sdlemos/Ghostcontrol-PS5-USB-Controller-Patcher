# Changelog

## 2.4.0

- **Compatibility Lab.** Mapeamento guiado de USB HID e Bluetooth Classic HID genérico, prévia com amostras novas, verificação de eixos e solturas, ensaio em jogo e reversão.
- **Perfis portáteis.** Salvar, exportar, importar e reutilizar perfis por identidade de hardware. O comparador distingue mapeamentos equivalentes, conflitos e variantes de controle.
- **Pareamento e suporte.** Setup abre a busca Bluetooth. A Toolbox mostra a etapa, preserva o resultado e inclui códigos Classic e SSP no relatório local. Os caminhos dedicados de controle continuam com prioridade.
- **Publicação.** A versão estável abre sem o aviso de beta. O guia corrige o caminho de importação e exportação para o serviço da Toolbox. A CI compila a tela de conexão.
- **Validação física.** Os logs confirmam o DS3 por USB e documentam a falha de autenticação do Joy-Con esquerdo na beta.3. O teste do Joy-Con segue aberto. O compartilhamento de perfis nesta versão é por arquivo.

## 2.4.0-beta.4 · Teste comunitário

- Bluetooth e Compatibility Lab preservam a última etapa encerrada do pareamento Classic e o código retornado pelo rádio. O log distingue a resposta local de capacidades SSP do evento recebido do controle. Premir Parear durante uma tentativa preserva o diagnóstico e estende a busca.
- O relatório de suporte inclui o resultado da tentativa, o total da busca e a última falha SSP. O arquivo segue sem endereços Bluetooth, chaves ou entradas brutas.
- O formulário de compatibilidade recebe relatos de testes físicos e de novos perfis. A ferramenta de revisão usa o mesmo parser AutoCompat da Toolbox mostra a impressão digital do relatório e compara contribuições para distinguir mapas equivalentes, conflitos e variantes de hardware.
- A CI verifica também os textos, as fontes da interface e o fluxo de configuração.

## 2.4.0-beta.3 · Diagnóstico de pareamento

- A aba Compatibility Lab mostra a etapa atual do pareamento Classic e explica quando o controle pode ser selecionado para mapear.
- Um enlace novo com autenticação silenciosa pode repetir a solicitação uma vez. O serviço preserva a negociação que já apresentou atividade e registra separadamente a confirmação vinda do rádio.
- Solicitações de conexão que não chegaram a ser enviadas deixam de ocupar o slot. O cancelamento pode ser reenviado quando a escrita local falha e mantém o enlace sob observação até o evento terminal.

## 2.4.0-beta.2 · AutoCompat Bluetooth

- O Compatibility Lab oferece pareamento pela própria aba e mapeamento portátil USB HID ou Bluetooth Classic HID genérico, com seleção pelo transporte e pelo descritor.
- Perfis salvos para o mesmo formato podem ser reabertos sem reaprender os controles. O novo enlace ainda precisa enviar uma entrada válida para o ensaio.
- O Bluetooth Classic repete solicitações de autenticação ou criptografia recusadas com intervalo e registra em qual etapa o enlace parou. Reconexões de DS4 Sony identificados tentam a autenticação mais cedo.
- A prévia Bluetooth usa o relatório aceito e o estado decodificado da mesma amostra. O transporte faz parte da identidade de cada perfil.

## 2.4.0-beta.1 · AutoCompat experimental

- A aba **Compatibility Lab** aprende e verifica ligações a um relatório USB HID, com prévia dos botões e eixos e confirmação de saída virtual separada do teste em jogo.
- Um perfil portátil usa VID/PID, interface, SHA-256 do descritor, ID e tamanho do relatório. Perfis locais podem ser reabertos e perfis de teste podem ser oferecidos a partir de `incoming.profile`.
- Um ensaio preserva o slot existente, neutraliza a saída antes da troca e valida relatórios novos. Controles com regras próprias mantêm a prioridade.
- A exportação voluntária gera um arquivo declarativo local. O catálogo online, a assinatura de publicação e o envio ao GitHub ficam em uma etapa posterior.
- A CI executa a suíte host e a mensagem do TCP 3232 distingue conexão silenciosa. A mensagem de abertura usa a versão do pacote.

## 2.3.0

- **Segundo DS4.** A busca Bluetooth volta a avançar quando o rádio deixa de confirmar o fim de uma busca anterior, preservando os controles que já estão ligados.
- **Reconexão.** O serviço usa vínculos já salvos ao iniciar. Uma tentativa de autenticação que falha desconecta aquela tentativa e preserva o vínculo. Desligar o rádio pela Toolbox fica registrado.
- **Controles salvos.** Apelido, usuário preferido, perfil e ações independentes de desconectar e esquecer.
- **Troca de controle.** Troca manual e reserva explícita de um controle já conectado para a mesma saída virtual. A troca zera os comandos anteriores e preserva o jogador e o slot virtual. A associação de fontes USB e Bluetooth usa escolha explícita na Toolbox.
- **Calibração.** Mede a faixa de repouso e o curso dos quatro eixos, mostra os valores antes e depois e só grava após confirmação para o controle Bluetooth Classic de identidade verificada. Leituras repetidas do mesmo relatório deixam de contar como novas amostras.
- **Pausa por título.** Regras por ID de jogo ou emulador deixam a saída virtual neutra enquanto aquele título é observado em execução.
- **Diagnóstico.** Exportação local de versão e revisão, IDs de produto, TCP 3232, estado do rádio, associação dos slots e primeira falha. O relatório exclui endereços, chaves, identificadores da conta e amostras brutas.

O ELF de teste anterior da busca Bluetooth recebeu confirmação física com dois DS4. Reconexão depois de reiniciar, troca de controle durante uma partida, calibração e pausa por título ainda precisam de testes no console com a build final.

## 2.2.8

- **Atualização.** Consulta independente ao fork e ao projeto original, com comparação por versão, resultado por canal e seleção explícita da origem. O instalador reutiliza o ZIP verificado do canal escolhido e confere o SHA-256 antes de extrair. O verificador usa o certificado de confiança embarcado, inclusive quando a pasta de dados ainda não existe.
- **Avisos nativos e diagnóstico.** Abertura, detecção, decodificação, porta TCP 3232 e primeira entrada aceita podem aparecer em notificações do sistema. As fontes do aplicativo passam a incluir os caracteres acentuados do português.
- **Conexão.** O diagnóstico por slot mostra a decodificação, a identificação, a atribuição ao usuário e a primeira entrada aceita. As novas tentativas Bluetooth ocorrem antes da criação do controle virtual quando a falha permite repetir a operação. O diagnóstico preserva a primeira falha da conexão.
- **Captura.** O assistente grava até 30 segundos de entrada do controle selecionado em `vpad.log`.
- **Correções de interface.** O painel passa a refletir a retirada da saída virtual, mesmo com o controle físico conectado, e a ação de parar a gravação fica acessível durante um passo guiado.
- **Usuários.** A configuração opcional por slot permite selecionar um usuário conectado. O diagnóstico confirma a atribuição do controle virtual.
- **Xbox USB.** O teste simulado cobre a inicialização GIP e a leitura de comandos do Xbox One `045e:02dd`.

### Testes pendentes no PS5

1. Com dois usuários conectados, teste DS4 no Jogador 1 e DualSense no Jogador 2. Repita com DualSense no Jogador 1 e DS4 no Jogador 2. Em cada combinação, confira se os comandos chegam ao jogador certo antes e depois de reconectar cada controle.
2. Teste um slot com o usuário configurado ausente. Confira o diagnóstico, entre com esse usuário e verifique se a atribuição é confirmada e a entrada chega ao jogador correto. Confira se a primeira falha continua disponível após a recuperação.
3. Com o DS4 Bluetooth conectado e a porta 3232 indisponível, confirme a falha inicial. Inicie o klogsrv e verifique se o slot chega a **InsertData · OK** mantendo a mesma conexão Bluetooth.
4. Faça uma rodada de conexão, entrada e reconexão com GH5, DS3, PS2 USB, Wii Remote com e sem Nunchuk e Xbox USB.
5. Confira os dois canais na Toolbox e faça o ciclo de baixar e instalar em um PS5 quando houver uma versão posterior disponível.

## 2.2.2 (product mirror)

Clean product source mirrored from the Ghostcontrol Toolbox 2.0 development tree.

- Native **Ghostcontrol Toolbox** homebrew title + **GhosttoothAPI** companion (no ShellUI injection).
- Controllers, Profiles, Guided Setup, Lights & Rumble, Bluetooth, Service, Diagnostics, About.
- Beta launch disclaimer with optional “Don’t show again”.
- USB + Bluetooth controller paths, profile import/export, GhostPad hooks, DualSense FX.
- README rebuilt around current console screenshots and brand assets.
- Host test suites, audit dumps, and session progress logs intentionally omitted from this repository.

## 1.0.5

Previous single-payload USB HID → virtual DualSense line (see git history before the 2.x rewrite).

- Supported controllers matrix, 8BitDo Ultimate 2C Wireless (XInput), research docs.
