# AutoCompat Bluetooth · 2.4.0-beta.2

## O que os registros do PS5 mostram

- No teste com Joy-Con esquerdo, a busca Classic começou e encontrou um candidato de classe `002508`. O rádio abriu o enlace duas vezes e o perdeu com motivo `0x08` cerca de 20 segundos depois, sem registrar modelo, criptografia ou canais HID. O terceiro enlace aparece no fim do arquivo. Como o registro não inclui a identidade do candidato, não é possível confirmar a partir dele que era o Joy-Con ou atribuir a falha a um comando específico.
- O DS3 USB `054c:0268` foi identificado. O comando de inicialização retornou erro e o serviço usou o descritor HID com o mapa DS3. O PS5 aceitou a primeira entrada do slot.
- O arquivo comunitário estava guardado em uma pasta chamada 2.2.8. O ELF nos trechos registrados declara a revisão `e1f9ef770425f33df26db689fccf5c5ffdbb4493`, correspondente à 2.3.0. Há sessões com DS4 e entrada virtual aceita, inclusive dois slots. Em tentativas posteriores um enlace reconectou e caiu com `0x13` em cerca de 32 a 86 ms, antes da criptografia. O log não prova a causa da decisão do controle.

## Alterações

- O serviço só marca um comando de segurança como enviado quando o transporte o aceita. Falhas no envio e falhas de criptografia atribuídas ao próprio enlace recebem espera curta e nova tentativa dentro do prazo original. Uma resposta sem identificador não reinicia vários enlaces. Na reconexão de DS4 Sony conhecidos, a autenticação pode começar logo após abrir o enlace.
- O diagnóstico distingue descoberta, autenticação, criptografia e canais HID, e registra VID/PID quando o anúncio fornece essa informação. A segurança da conexão e a criação do dispositivo virtual continuam usando as provas existentes.
- A aba **Compatibility Lab** oferece pareamento e seleção USB/Bluetooth. Para o modo portátil Bluetooth Classic, o dispositivo precisa estar autenticado, oferecer uma identidade VID/PID e um descritor HID íntegro de relatório único, e enviar um relatório que o decoder aceite. Drivers dedicados seguem disponíveis para remapeamento convencional quando aparecem na lista.
- O arquivo de perfil distingue USB e Bluetooth Classic. Uma correspondência exata de perfil local salvo com comprovante de confirmação válido permite pular o reaprendizado. O serviço ainda espera a primeira entrada válida da conexão atual antes de permitir confirmação em jogo.
- O arquivo exportado pode ser compartilhado e importado em outro console com esta beta. O catálogo remoto assinado e o envio pelo aplicativo continuam em uma etapa própria.

## Teste no PS5

1. Com a beta instalada, abra **Compatibility Lab** e use **Parear Bluetooth**. No Joy-Con esquerdo da primeira geração, mantenha **SYNC** pressionado até os LEDs piscarem.
2. Depois do pareamento, mova um controle ou pressione um botão e abra **Escolher USB ou Bluetooth**. Se o Joy-Con não estiver na lista, salve `vpad.log` e `app-service.log` após o fim da tentativa para identificar o último estágio.
3. Repita com o DS3 USB e os dois DS4. Teste também a reconexão dos dois DS4 e confira se o DualSense e a guitarra continuam respondendo.
4. Para verificar o modo portátil Bluetooth, use um controle Bluetooth Classic HID genérico com descritor compatível. Aprenda os comandos, confira o teste em jogo, salve e reconecte para verificar **Usar perfil salvo**.

Os testes do PC cobrem os comandos de segurança aceitos e recusados, a entrega atômica de estado e relatório, a identidade de cada transporte e a proteção do slot. O pareamento e o uso em jogo dessa beta ainda precisam de teste físico.
