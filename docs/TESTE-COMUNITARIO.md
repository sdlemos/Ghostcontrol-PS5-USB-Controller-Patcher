# Ghostcontrol 2.4.0-beta.4

Versão de teste comunitário do fork `sdlemos`. Instale o ZIP completo para
atualizar a interface e o serviço juntos. Se carregar o ELF separadamente,
confirme em **About** que a versão do serviço corresponde à da Toolbox.

## Joy-Con esquerdo no PS5

Na beta.3, o rádio registrou **Joy-Con (L)** em duas buscas e abriu as duas
conexões Classic. O rádio confirmou a resposta ao pedido de chave local.
Depois pediu as capacidades SSP. A primeira tentativa terminou com `0x22`, tempo de resposta da negociação
esgotado. A segunda perdeu a conexão com `0x08`, tempo de supervisão do
enlace esgotado, antes de completar a autenticação. [Códigos HCI do Bluetooth](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-60/out/en/architecture%2C-change-history%2C-and-conventions/controller-error-codes.html) Nenhuma chegou aos canais HID.
O DS3 USB enviou a primeira entrada virtual com sucesso na mesma sessão,
com fluxo TCP 3232 observado.

A beta.4 registra a confirmação do rádio ao comando de capacidades SSP e
a chegada da resposta do controle quando observada. **Bluetooth** e
**Compatibility Lab** preservam o resultado da última tentativa. O código
HCI aparece quando disponível. O pareamento do Joy-Con esquerdo continua
pendente de confirmação no PS5.

## Como participar

1. Em **Bluetooth** ou **Compatibility Lab**, selecione **Parear Bluetooth**.
   No Joy-Con da primeira geração, mantenha **SYNC** pressionado até os LEDs
   piscarem. Após conectar, pressione um botão e abra **Escolher controle**.
2. Teste conexão, comandos no jogo e reconexão. Em perfis portáteis,
   confira também a soltura dos botões e a volta dos eixos ao neutro.
3. Em **Diagnostics → Export support report**, gere
   `/data/ghostcontrol-app-service/exports/ghostcontrol-diagnostics.txt`.
   O resumo inclui versão, revisão, TCP, rádio, tentativas Classic,
   última falha SSP e estado dos slots. Informe firmware, transporte, marca
   e modelo junto com o arquivo no canal em que recebeu a beta. Quando o
   repositório habilitar **Issues**, use o formulário de compatibilidade.
4. Para contribuir com um perfil, use **Exportar para revisão** no
   [Compatibility Lab](AUTOCOMPAT.md) e compartilhe o `contribution.profile`.
   Outro participante pode importá-lo como `incoming.profile` e testar o
   mesmo modelo sem trocar de build. Use a revisão comercial do modelo.

## Revisar um perfil contribuído

O utilitário aceita até 4095 bytes e usa o parser AutoCompat do PS5. A saída
tem transporte, VID/PID, interface, ID, tamanho do relatório e SHA-256 do
descritor. Esses campos distinguem controles que compartilham VID/PID.
O teste em jogo continua sendo a confirmação do comportamento.

A partir da raiz do repositório, no Linux ou WSL:

```sh
cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Icore/src \
  tools/diagnostics/review-profile.c \
  core/src/gc_autocompat.c core/src/gc_hid.c core/src/gc_profile.c \
  core/src/gc_ini.c core/src/gc_rawmap.c -lm -o /tmp/ghostcontrol-review-profile
/tmp/ghostcontrol-review-profile contribution.profile
```

Para conferir se uma contribuição substitui com segurança outro perfil do
mesmo controle, compare os dois arquivos:

```sh
/tmp/ghostcontrol-review-profile --compare perfil-atual.profile contribution.profile
```

- `same-mapping` (0) confirma a mesma identidade e os mesmos comandos. Rótulos
  comerciais e a ordem das ligações podem variar.
- `mapping-conflict` (3) identifica dois mapas diferentes para a mesma
  identidade. Preserve ambos até validar os comandos no PS5.
- `different-controller` (4) indica uma identidade diferente. Ambos podem
  coexistir como perfis de hardware distintos.

O verificador rejeita entradas inválidas com código 1 e falhas de leitura
com código 2. Ele deixa os arquivos intactos.

## Testes comunitários

| Caso | Resultado a registrar |
| --- | --- |
| Joy-Con esquerdo e direito, um por vez | Última etapa, primeira entrada e reconexão |
| Dois DS4 Bluetooth e DualSense | Uso simultâneo, desligamento individual e reconexão |
| Wii Remote com e sem Nunchuk | Botões, eixos e reconexão |
| DS3, PS2 e GH5 por USB | Mapeamento, entrada em jogo e soltura dos comandos |
| Perfil portátil entre consoles | Correspondência, teste em jogo e reversão |
| Retorno de repouso e atualização | Retomada de controles e versão ativa do serviço |

Nesta beta, os perfis circulam por troca voluntária de arquivos. A oferta
automática pela rede ainda depende de um catálogo assinado com revisão de
perfis e revogação.
