# Revisão Ghostcontrol 2.3.0 e AutoCompat

A base local e a `main` pública apontavam para
`e1f9ef770425f33df26db689fccf5c5ffdbb4493` no início do trabalho. Os arquivos
anexados foram tratados como propostas de engenharia. O alvo de estabilização
é 2.3.1. O alvo do Lab é 2.4.0, pela adição compatível de funcionalidades.
A versão pública continua sendo 2.3.0.

## Três primeiras alterações

| Etapa | Arquivos e decisão | Verificação |
| --- | --- | --- |
| Estabilização | `.github/workflows/ci.yml`, mensagem da versão na Toolbox e mensagem de TCP com conexão silenciosa. | Executar a suíte host no ambiente Linux. Aguardar evidência física separada. |
| Contrato portátil | `gc_autocompat.*`, `gc_usb.c` e replay host. Reutiliza o descritor HID real, `GcProfile` e o decoder existente. | Rejeitar esquema, coordenadas, tamanhos e campos indevidos. Repetir um relatório sem gerar uma nova soltura. |
| Assistente de ensaio | `gc_service_features.c`, `gc_service_inject.c` e a aba Compatibility Lab. Testa o mapa na mesma fonte física. O slot virtual existente continua sob a política normal. | Ensaiar conexão, prévia, confirmação virtual, teste humano, rollback, exportação e importação. |

## Inventário de conflitos e dependências

| Ideias da auditoria | O que se confirmou na base | Decisão nesta etapa |
| --- | --- | --- |
| I01, I28 | A suíte host existia. O workflow de CI executava verificação das ferramentas. GH5 e PS2 já têm caminhos próprios. | Adicionada a suíte ao workflow. Preservados os drivers e a política de VDA. |
| I02, I20, I21, I27 | Diagnóstico registra etapas e o relatório local já filtra dados sensíveis. A evidência de um InsertData aceito é diferente do teste em jogo. | Mensagem de TCP mais precisa, status separado do ensaio e roteiro físico. Taxas por fonte e matriz comunitária ficam para testes dedicados. |
| I03, I25, I29 | O Setup já tem captura guiada no log. | Replay sintético acrescentado para o perfil portátil. Captura estruturada de dispositivos reais, teste mutacional e medição de latência exigem fixtures próprias. |
| I04, I05, I26 | Setup, perfis INI e importação local existem. Atualizador instala a Toolbox, com outro contrato. | Reutilizados os dois primeiros com formato portátil independente. Importação local usa correspondência exata. Rede de distribuição depende de catálogo assinado. |
| I06, I07, I08 | Calibração linear individual de BT Classic existe. USB, LE e controles idênticos exigem identidade persistente separada. | A prévia testa botões e extremos. Doctor, máscara de defeito e deadzone radial ficam para uma etapa independente da confiança por instância. |
| I09, I14 | Handoff atual alterna entradas. Composição simultânea e Joy-Con combinado mudam a propriedade da saída. | A fusão ficou fora, conforme a preferência anterior. Joy-Con requer uma fonte composta e teste de desconexão unilateral. |
| I10, I12, I13, I15, I16, I17, I24 | Rádio interno, recuperação e feedback têm implementação própria. Recursos de PRs abertos do OmniPad não comprovam suporte no Ghostcontrol. | Backend externo, suspensão, gate PS e adaptadores precisam de prova isolada. A etapa portátil não mexe no rádio, em memória de processos ou em APIs privilegiadas. |
| I11, I18, I19, I22, I23 | Pausa por título, perfis e atualizador existem. O formato de gamepad e o relatório HID disponível limitam a compatibilidade. | O escopo portátil cobre somente a entrada USB HID já decodificável. Pausa por slot, touch e integração de payload manager são independentes. |
| I30 | O IPC já verifica que o par é o próprio console. | Usado o IPC existente. Nenhum endpoint web novo ou token de escrita é distribuído. |

O OmniPad foi usado como referência de ideias. Esta implementação utiliza
o código e a licença GPL-3.0-or-later do Ghostcontrol e não adiciona código,
firmware ou binário de terceiros ao diff.

## Catálogo comunitário

Contribuições passam primeiro por revisão. O GitHub pode receber uma issue
ou um PR com o perfil exportado e a ficha do teste voluntário. Uma automação
futura precisa de um serviço de contribuições isolado e de uma GitHub App
com permissões restritas no servidor. Nenhuma credencial entra no console.

O catálogo precisa de manifesto assinado por chave de mantenedor, sequência
monotônica, hashes dos perfis, regras de revogação e cache da última versão
válida. Um perfil baixado passa pelo mesmo parser e pela comparação completa
de identidade. A Toolbox oferece a opção de testar antes de ativar. O conteúdo
publicado é dado passivo. A partir de um leitor já instalado, publicar uma
nova regra compatível no catálogo é suficiente para distribuir o mapeamento.

## Matriz para o firmware 11.60 com OnionHEN

| Caso | Evidência exigida | Estado nesta etapa |
| --- | --- | --- |
| USB HID genérico, dois clones | Hash/interface diferentes não oferecem o mesmo perfil. Botões, eixos, reutilização local e reversão em jogo. | Replay host cobre o contrato. Consoles pendentes. |
| GH5 `12BA:0100` e PS2 `0810:0001` | Trastes, strum, whammy e diagonais nas rotas originais. | Ensaio físico pendente nesta build. |
| DS3 original e clones, DS4 USB/BT, Wii/Nunchuk, Xbox GIP e 8BitDo | Conectar, jogar, soltar, remover e reconectar. | Ensaio físico pendente nesta build. |
| DS4 duplo, DualSense, dois usuários e handoff | Isolamento por jogador e nenhuma entrada presa. | Ensaio físico pendente nesta build. |
| TCP 3232 ausente e recuperação | Sem saída aceita antes da evidência VDA. Provar recuperação quando klogsrv voltar. | Ensaio físico pendente nesta build. |
| Repouso e retorno | Sem perda indevida de DualSense ou duplicação de slots. | Ensaio físico pendente nesta build. |

Para cada caso, guardar build e SHA-256, versão do firmware e HEN, variante,
transporte, VID/PID, dados de verificação redigidos e observação em jogo.
