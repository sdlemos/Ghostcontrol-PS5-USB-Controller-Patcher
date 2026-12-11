# Compatibility Lab e perfis portáteis

O assistente está na aba **Compatibility Lab**. O ensaio portátil cobre USB HID e Bluetooth Classic HID genérico quando há VID/PID, descritor completo e um só formato de entrada. A aba também oferece edição convencional para controles conhecidos. Controles que precisam de inicialização proprietária, receptor especial ou um transporte ainda ausente precisam de trabalho no driver.

## Fluxo no console

1. Conecte por USB ou selecione **Parear Bluetooth** no **Compatibility Lab**. No Joy-Con, segure SYNC junto ao trilho até os LEDs piscarem. Quando chegar a primeira entrada, use **Escolher controle**. Use outro controle para navegar durante o ensaio.
2. Selecione **Mapear controle**. Responda aos pedidos de botões e eixos. Pule o que o aparelho não possui.
3. Selecione **Testar mapeamento** e depois **Testar próximo** até completar os itens. Um botão precisa aparecer no painel e voltar a soltar. Um analógico precisa chegar aos extremos e voltar ao neutro. A prévia usa relatórios novos da mesma conexão.
4. Selecione **Testar no PS5**. A saída virtual existente precisa estar pronta, com usuário e slot válidos. Quando aparecer **Entrada virtual aceita**, verifique o comportamento em um jogo. Volte e selecione **Funcionou no jogo** quando tiver conferido o resultado.
5. Informe a marca, o modelo e a revisão comercial separados por vírgula, por exemplo `Marca,Modelo,V2`. Use o dado comum ao modelo. O número de série individual não é necessário.
6. **Salvar neste PS5** cria um arquivo para a impressão digital daquele controle. Na próxima conexão, selecione o controle e **Usar perfil salvo** para testar diretamente a saída no PS5. Um arquivo sem comprovante local válido passa pela verificação dos comandos. **Reverter** desativa o mapa de ensaio na conexão atual.

Quando um arquivo de teste for recebido de outra pessoa, coloque-o em
`/data/ghostcontrol-app-service/autocompat/incoming.profile` e use **Importar perfil de teste**. Transfira um arquivo regular com acesso de leitura e escrita para o proprietário (`0600`).
Ao selecionar o controle, a Toolbox oferece o arquivo que já está na pasta se o formato coincidir.
O teste só abre quando transporte, VID/PID, interface, hash do descritor, ID e comprimento do relatório coincidem. A interface USB usa seu próprio número e Bluetooth Classic usa 0 nesse campo. Um perfil e uma regra local já selecionados têm prioridade. Os drivers dedicados continuam no caminho próprio.

## Contribuir

**Exportar para revisão** cria `/data/ghostcontrol-app-service/autocompat/contribution.profile`.
O arquivo contém a identificação comercial fornecida, o formato público do
descritor e as regras de entrada. A verificação no jogo é uma confirmação do
participante. Inclua o firmware, o build do Ghostcontrol e o que testou ao
compartilhar o arquivo voluntariamente com o mantenedor. Use o [roteiro de teste comunitário](TESTE-COMUNITARIO.md) para abrir um relato e validar o formato antes da revisão.

O formato 1 é texto declarativo com cabeçalho fixo, até 4095 bytes.
Os vínculos aceitos são `hid.button.*` e `hid.axis.*`, com coordenadas
limitadas ao relatório. O botão PS fica fora do formato portátil. O perfil
não carrega identificadores de conta, chaves Bluetooth, serial individual,
endereços ou amostras cruas. A exportação preserva o perfil local existente.

O canal colaborativo completo depende de fila revisada, catálogo com
assinatura verificável, cache e revogação. A 2.4.0 usa a troca de arquivos para permitir o ensaio entre consoles. Veja o fluxo proposto no
[relatório da revisão](AUTOCOMPAT-REVISAO.md).

## Verificação

A suíte `bash run_host_tests.sh` inclui replay do parser e das transições de
botão. A suíte da interface é `make -C ui test`. No PS5, registre o SHA-256 do
ELF, firmware, HEN e VID/PID antes de testar. Faça uma entrada e uma soltura
de cada botão e eixo, retire e reconecte o USB, reverta a seleção e verifique
que o DualSense e os demais jogadores mantêm o controle. Sem klogsrv,
o teste virtual deve permanecer indisponível até a recuperação da porta 3232.
