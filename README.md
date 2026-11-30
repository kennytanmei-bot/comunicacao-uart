# Aula 10 · Comunicação UART com Zephyr

**Dupla** — Davi Lourenço Leone Evangelista (NUSP 17885430) e Kenny Tan Mei (NUSP 16987630).

A atividade de sincronismo, detecção de colisão e integridade está em [Aula 12](aula12/README.md).

O projeto usa a FRDM-KL25Z com Zephyr RTOS 4.2.0 e PlatformIO no VS Code. A primeira etapa implementa um Echo Bot. A segunda envia pacotes a cada cinco segundos e alterna a janela de recepção usando a UART Async API.

## Compilar, gravar e testar

Abra a pasta que contém `platformio.ini` no VS Code. Use o terminal do PlatformIO ou execute as tarefas **Build** e **Upload** do ambiente selecionado. Os ambientes `echo_bot` e `async_api` geram firmwares separados. Grave e teste uma etapa por vez.

No Windows, o Device Tree Compiler e o Kconfig falharam ao ler a pasta `Comunicação UART` por causa dos acentos no caminho. Copie os arquivos do projeto para uma pasta cujo caminho completo seja ASCII, como `C:\Users\Aluno\Documents\Aula10-UART`, e abra essa pasta no VS Code. A compilação de verificação usou uma cópia em um caminho ASCII.

Conecte a placa ao PC com um cabo de dados na porta mini-USB **OpenSDA**, junto ao botão de reset. A UART0 usa PTA1 para RX e PTA2 para TX. A interface serial do OpenSDA faz a ponte com o PC, sem necessidade de fios adicionais. O PlatformIO usa o protocolo de gravação `mbed` por padrão. Essa opção requer que o OpenSDA apresente uma unidade de gravação reconhecida pelo PlatformIO. [Documentação da placa no Zephyr](https://docs.zephyrproject.org/latest/boards/nxp/frdm_kl25z/doc/index.html) · [Documentação da placa no PlatformIO](https://docs.platformio.org/en/stable/boards/freescalekinetis/frdm_kl25z.html)

```powershell
pio run
pio run -e echo_bot -t upload
pio device list
pio device monitor -e echo_bot --eol CRLF
```

O terminal usa **115200 baud, 8 bits de dados, sem paridade, um bit de parada e sem controle de fluxo**. Desative o eco local. Para a segunda etapa, substitua `echo_bot` por `async_api` nos comandos de gravação e de monitoramento. Feche o monitor serial antes de rodar o teste automático.

O ZIP de entrega inclui os binários compilados em `firmware/echo_bot.bin` e `firmware/async_api.bin`. Se o firmware do OpenSDA da sua placa apresentar uma unidade de gravação compatível com o protocolo `mbed`, você também pode copiar o binário da etapa para essa unidade.

O teste com a placa envia os dados de entrada, verifica as respostas e grava a sessão em `docs/evidence/echo_bot/` ou `docs/evidence/async_api/`. No terminal do PlatformIO, os comandos abaixo usam o Python que acompanha a extensão, que já inclui o pySerial. Substitua `COM5` pela porta mostrada em `pio device list` e pressione **RESET** quando o script pedir. Grave o firmware correspondente antes de cada comando.

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tests/serial_check.py echo_bot COM5
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tests/serial_check.py async_api COM5
```

## Etapa 1 · Echo Bot

A UART0 recebe os bytes por interrupção. A rotina de recepção monta a linha e coloca o resultado em uma fila Zephyr de dez posições. A thread principal aguarda a fila e usa `uart_poll_out()` para enviar o prefixo `Echo: `, os bytes armazenados e o terminador CRLF. CR, LF e CRLF encerram uma linha. Uma linha vazia gera um eco. Linhas longas preservam os primeiros 31 bytes, ganham o sufixo ` [truncada]` e descartam o excedente até o delimitador. [Exemplo UART echo do Zephyr 4.2](https://docs.zephyrproject.org/4.2.0/samples/drivers/uart/echo_bot/README.html)

### Casos de teste

**Pré-condição comum** — firmware `echo_bot` gravado, terminal configurado e mensagem `Echo Bot pronto. Envie uma linha.` recebida após reset.

| Caso | Procedimento | Critério de aceitação |
| --- | --- | --- |
| CT1 · Eco básico | Enviar `Hello World!<CR>`. | Receber `Echo: Hello World!<CR><LF>` uma vez. |
| CT2 · Linha vazia | Enviar somente `<CR><LF>`. | Receber `Echo: <CR><LF>` uma vez. Nenhuma segunda resposta em 250 ms. |
| CT3 · Linha longa | Enviar `ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ<LF>`. Em seguida, enviar `ok<CR><LF>`. | Receber `Echo: ABCDEFGHIJKLMNOPQRSTUVWXYZ01234 [truncada]<CR><LF>`, seguido de `Echo: ok<CR><LF>`. Nenhuma linha extra em 250 ms. |

### Implementação

- [Firmware do Echo Bot](src/echo_bot/main.c) — mantém a recepção por interrupção e a transmissão por polling. A fila desacopla a interrupção do envio.
- [Parser de linhas](src/echo_bot/line.c) — agrupa CRLF em um único delimitador, preserva a linha vazia e sinaliza truncamento. Os testes no computador compilam esse mesmo arquivo.

### Evidências

CT1, CT2 e CT3 passaram no teste do parser com GCC no computador. O teste cobre também uma linha exatamente no limite de 31 bytes e a primeira linha após um truncamento. Consulte o [log do teste do parser](docs/evidence/echo_bot/teste-host.txt) e o [código do teste](tests/echo_line_test.c).

O PlatformIO compilou os dois firmwares com o Zephyr 4.2.0. A compilação reportou 10.060 bytes de flash e 4.914 bytes de RAM para o Echo Bot, e 15.364 bytes de flash e 4.724 bytes de RAM para a etapa assíncrona. [Log de compilação](docs/evidence/build/platformio.txt)

CT1, CT2 e CT3 passaram na FRDM-KL25Z pela COM6. O teste confirmou o eco básico, uma única resposta à linha vazia e o truncamento aos 31 bytes, seguido pelo eco normal da próxima linha. [Log serial do Echo Bot](docs/evidence/echo_bot/serial-20261130-135715-355920.txt)

### Diagrama de sequência

![Diagrama de sequência do Echo Bot](docs/sequence-diagrams/echo_bot.svg)

[Código D2 do Echo Bot](docs/sequence-diagrams/echo_bot.d2)

## Etapa 2 · UART Async API

O primeiro grupo de pacotes começa em torno de cinco segundos após a inicialização. A thread agenda os próximos grupos em prazos absolutos de cinco segundos para evitar que o tempo de transmissão se some ao período. A quantidade de pacotes percorre a sequência 1, 2, 3 e 4, repetindo a sequência para que o teste possa conferir a quantidade e a ordem. Após os grupos ímpares, a aplicação abre uma janela RX e permanece em recepção até o próximo grupo. Após os grupos pares, a recepção fica fechada. Essa alternância segue a janela de recepção a cada dois grupos do exemplo oficial. [Exemplo UART Async API do Zephyr 4.2.0](https://github.com/zephyrproject-rtos/zephyr/tree/v4.2.0/samples/drivers/uart/async_api)

O driver LPSCI do Zephyr 4.2.0 oferece a API por interrupções para a UART0 da FRDM-KL25Z. O projeto registra um dispositivo local que implementa as chamadas assíncronas usadas pela atividade em cima dessas interrupções. A transmissão com `uart_tx()` retorna logo após armar o TX, e o fim físico do último byte gera `UART_TX_DONE`. A recepção usa `uart_rx_enable()` e dois buffers de 32 bytes. `UART_RX_RDY` entrega os bytes novos por buffer cheio, por inatividade de aproximadamente 3 ms ou ao fechar a janela. A atividade não usa DMA nem cancelamento de TX. [Devicetree da placa no Zephyr 4.2.0](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/dts/arm/nxp/nxp_kl25z.dtsi) · [Driver LPSCI do Zephyr 4.2.0](https://github.com/zephyrproject-rtos/zephyr/blob/v4.2.0/drivers/serial/uart_mcux_lpsci.c)

Durante a janela aberta, a aplicação acumula até 128 bytes e conta o excedente. No grupo seguinte, já com RX fechado, envia um resumo e os dados em hexadecimal e ASCII pela mesma UART0. Dessa forma, o relatório não transmite dentro da janela que está sendo medida. Com o RX lógico fechado, os bytes que chegam ao periférico são drenados e descartados.

### Casos de teste

**Pré-condição comum** — firmware `async_api` gravado, PC pronto para receber e placa reiniciada com o teste aberto.

| Caso | Procedimento | Critério de aceitação |
| --- | --- | --- |
| CT1 · Transmissão periódica | Capturar os quatro primeiros cabeçalhos `[TX]` e as linhas `[PACOTE]` associadas. | Os ciclos 1 a 4 contêm respectivamente 1 a 4 pacotes. Os índices começam em 1 e cada pacote chega uma vez, na ordem. |
| CT2 · Recepção | Enviar 45 bytes em duas partes durante `[RX] ABERTO` do ciclo 1. Enviar `IGNORADO` durante `[RX] FECHADO` do ciclo 2. Manter a janela do ciclo 3 sem novas entradas. | O ciclo 2 relata os 45 bytes na ordem original, sem descarte nem erro. O ciclo 4 relata zero bytes, comprovando que a mensagem da janela fechada não passou para a seguinte. |
| CT3 · Temporização | Registrar `t_ms` dos quatro cabeçalhos `[TX]` e a hora monotônica de chegada no PC. | O primeiro grupo e os três intervalos medidos pela placa ficam em 5.000 ± 50 ms. Os três intervalos medidos no PC ficam em 5,0 ± 0,35 s, considerando a latência do USB e do sistema operacional. |

### Implementação

- [Aplicação assíncrona](src/async_api/main.c) — agenda os grupos, usa as chamadas públicas da API, alterna as janelas e registra os bytes recebidos.
- [Adaptador para a UART0](src/async_api/uart_adapter.c) — conecta a API pública às interrupções do periférico, gerencia os dois buffers RX e emite os eventos de conclusão. A aplicação obtém pela função `aula10_uart_async_get()` a mesma instância do dispositivo que o Zephyr inicializa.
- [Configuração do PlatformIO](platformio.ini) e [configuração Async do Zephyr](zephyr/async.conf) — selecionam o ambiente, fixam a versão e ativam a API para a segunda etapa.

### Evidências

A compilação para o microcontrolador MKL25Z128VLK4 está registrada no [log do PlatformIO](docs/evidence/build/platformio.txt). No computador, o [teste do adaptador](tests/async_adapter_test.c) simulou as interrupções e os temporizadores. O [log do teste](docs/evidence/async_api/teste-host.txt) confirma a conclusão de TX, a troca de buffers RX, a entrega por inatividade e o descarte fora da janela.

CT1, CT2 e CT3 passaram na FRDM-KL25Z pela COM6. As rajadas tiveram 1, 2, 3 e 4 pacotes em ordem. A janela aberta recebeu 45 bytes íntegros e a mensagem enviada com RX fechado foi descartada. A placa marcou 5.000 ms para o primeiro grupo e para cada intervalo seguinte. No PC, os três intervalos medidos foram 5,016 s, 5,000 s e 4,984 s. [Log serial da Async API](docs/evidence/async_api/serial-20261130-135758-349939.txt) · [Roteiro automático](tests/serial_check.py)

### Diagrama de sequência

![Diagrama de sequência da UART Async API](docs/sequence-diagrams/async_api.svg)

[Código D2 da UART Async API](docs/sequence-diagrams/async_api.d2)

## Conclusão

Os seis casos passaram na FRDM-KL25Z. O Echo Bot preservou o comportamento esperado para linhas vazias e longas. A etapa assíncrona manteve os intervalos de cinco segundos e entregou os dados recebidos na janela aberta. O principal desafio foi usar as interrupções da UART0 para implementar os eventos assíncronos e garantir que a aplicação acessasse a instância do adaptador inicializada pelo Zephyr.
