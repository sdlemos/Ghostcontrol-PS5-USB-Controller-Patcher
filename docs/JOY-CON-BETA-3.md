# Joy-Con esquerdo e Compatibility Lab · 2.4.0-beta.3

## Registro de 10 de dezembro de 2026

O `vpad.log` identifica o serviço como `4477fddf4714beec0864d388a43ff4b40c5483c3`, a beta.2. A busca encontrou um candidato Classic de classe `002508`, sem VID/PID no anúncio. Em duas tentativas, a conexão foi aberta e caiu com motivo `0x08` cerca de 20 segundos depois, durante a espera pela autenticação. O log não contém identificação conclusiva do candidato, confirmação de pareamento ou abertura de canais HID. A terceira tentativa iniciou uma conexão que não chegou a registrar sua abertura.

Depois, o DS3 USB teve a identidade confirmada pela porta TCP 3232 e sua primeira entrada foi aceita. Essa passagem permite separar a falha anterior, que ocorre no Bluetooth, do funcionamento do dispositivo virtual e da porta de logs nesta sessão.

## Alterações da beta.3

- Para uma tentativa Classic de pareamento que não mostra progresso, o serviço pode repetir a solicitação de autenticação uma vez após três segundos. A negociação já iniciada segue dentro do prazo original do enlace. Se o rádio pedir uma chave que ainda não existe, a contagem recomeça quando ele confirmar o recebimento da resposta. Autenticação e criptografia continuam exigidas.
- O log registra o envio local e os eventos de segurança recebidos. Se o anúncio trouxer o nome exato do Joy-Con esquerdo ou direito, ele também aparece no diagnóstico. O nome anunciado não autoriza a conexão nem substitui a identificação real do modelo.
- Uma solicitação de conexão que falha no envio libera sua reserva. Uma falha ao enviar o cancelamento permite tentativa posterior. O serviço envia uma solicitação Classic por vez e mantém a reserva de uma operação aceita até o evento terminal. Conexões já existentes no rádio são preservadas. Se o rádio confirmar que a conexão Classic já havia sido aberta, o serviço encerra somente a conexão dessa tentativa. [Especificação HCI do Bluetooth](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core_v7.0/out/en/host-controller-interface/host-controller-interface--hci--functional-specification.html)
- **Bluetooth** e **Compatibility Lab** mostram a etapa em curso. A lista de mapeamento só oferece um controle quando a entrada está disponível. Para uso sem fio, o caminho apresentado na Toolbox é o botão **Parear Bluetooth**.

## Teste no console

Instale o ZIP completo para receber a interface atualizada junto com o ELF. Abra
**Compatibility Lab**, selecione **Parear Bluetooth** e mantenha pressionado
**SYNC** no Joy-Con até os LEDs começarem a piscar. Após o
pareamento, pressione um botão e use **Escolher controle**. Se continuar em
autenticação, salve o `vpad.log` desde o início da tentativa até o encerramento. [Guia de pareamento da Nintendo](https://en-americas-support.nintendo.com/app/answers/detail/a_id/22416)

O replay no PC cobre autenticação silenciosa, negociação já iniciada e
cancelamento após falha no envio. A confirmação do Joy-Con esquerdo no console
continua pendente.
