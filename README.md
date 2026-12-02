# Aula 12 · Sincronismo, colisão e integridade

| Integrante | NUSP |
| --- | --- |
| Davi Lourenço Leone Evangelista | 17885430 |
| Kenny Tan Mei | 16987630 |

[Enunciado da Aula 12](https://github.com/vthayashi/PSI-Microcontroladores2-Aula12)

## 1. Modelagem

### 1.1 Sincronismo por botão

Depois de ligar, cada placa aguarda o botão. O mesmo botão aterra as duas entradas e cada firmware registra o início de um ciclo de 10 s. A começa em TX e B em RX. Após 5 s, elas trocam de papel e, após mais 5 s, voltam ao início do ciclo. Um novo acionamento reinicia a referência nas duas placas. O debounce filtra oscilações do contato. Diferenças entre os relógios podem acumular desvio. Nesta atividade, o botão permite corrigir o desvio manualmente. Um sistema que opere por longos períodos sem intervenção precisaria se ressincronizar periodicamente.

```mermaid
stateDiagram-v2
    [*] --> Espera
    Espera --> Primeira : Botão
    Primeira : A transmite e B recebe
    Segunda : A recebe e B transmite
    Primeira --> Segunda : 5 s
    Segunda --> Primeira : 5 s
    Segunda --> Primeira : Botão
    Primeira --> Primeira : Botão reinicia o relógio
```

### 1.2 Detecção de colisão

Cada placa escuta por pelo menos 250 ms no começo do turno TX. Antes de cada envio, também verifica se ficou 250 ms sem receber bytes. Ao detectar ocupação, adia o envio e tenta de novo no mesmo turno. A ligação entre as placas usa dois fios cruzados de UART, então a colisão aqui é uma sobreposição lógica dos turnos. Uma transmissão iniciada no mesmo instante pelas duas placas pode escapar da escuta prévia, inclusive em novas tentativas simultâneas. O teste provoca uma sobreposição em que uma placa já está transmitindo quando a outra começa a escutar.

```mermaid
stateDiagram-v2
    [*] --> Espera
    Espera --> Escuta : Botão no papel A
    Espera --> Recebe : Botão no papel B
    Recebe --> Escuta : Abre turno TX
    Escuta --> Envia : Canal silencioso por 250 ms
    Escuta --> Ocupado : Há atividade recente
    Ocupado --> Escuta : Nova tentativa
    Envia --> Escuta : Próximo envio
    Escuta --> Recebe : Abre turno RX
    Ocupado --> Recebe : Abre turno RX
    Envia --> Recebe : Abre turno RX
```

### 1.3 Verificação de integridade

O quadro tem `@`, dois dígitos hexadecimais de comprimento, dois dígitos de CRC-8, o texto e `LF`. O CRC usa polinômio `0x07` e começa em zero, cobrindo o comprimento e os bytes do texto. O comprimento detecta perdas ou acréscimos de bytes. Uma troca de caractere pode manter o comprimento, por isso também se compara o CRC. Um quadro sem fim é rejeitado após 150 ms sem novos bytes ou na troca de turno. Um novo `@` permite retomar o enquadramento.

```mermaid
stateDiagram-v2
    [*] --> EsperaBotao
    EsperaBotao --> EscutaTX : Botão no papel A
    EsperaBotao --> EsperaInicio : Botão no papel B
    EscutaTX --> Envia : Canal livre
    EscutaTX --> EscutaTX : Canal ocupado
    Envia --> EscutaTX : Próximo envio
    EscutaTX --> EsperaInicio : Abre turno RX
    EsperaInicio --> LeQuadro : Recebe @
    LeQuadro --> LeQuadro : Novo @ reinicia o quadro
    LeQuadro --> Aceita : LF e comprimento e CRC corretos
    LeQuadro --> Rejeita : Erro, excesso ou timeout
    Aceita --> EsperaInicio : Continua RX
    Rejeita --> EsperaInicio : Continua RX
    EsperaInicio --> EscutaTX : Abre turno TX
    LeQuadro --> EscutaTX : Abre turno TX e descarta fragmento
```

O botão pode reiniciar os diagramas 2 e 3 de qualquer estado. A escolhe escuta TX e B escolhe RX.

## 2. Montagem e firmware

Duas FRDM-KL25Z, cabos de dados OpenSDA, jumpers e um botão normalmente aberto. O teste de colisão usa dois botões independentes. Use os sinais de 3,3 V e alimente cada placa pela sua USB. [Pinagem oficial FRDM-KL25Z](https://www.nxp.com/docs/en/supporting-information/FRDM-KL25Z-Quick-Reference-Card.pdf)

| Sinal | Ligação |
| --- | --- |
| UART entre placas | A PTE20 (J10 pino 1) → B PTE21 (J10 pino 3), B PTE20 → A PTE21. Conecte os GNDs (J9 pino 14). |
| Botão compartilhado | D2 (PTD4, J1 pino 6) das duas placas em um terminal. O outro terminal vai a GND. |
| Papel | D3 (PTA12, J1 pino 8) aberto para A. Ligue D3 a GND para B antes de reiniciar. |
| Injeção de falhas | D5 (PTA5, J1 pino 12) aberto no funcionamento normal. Ligue D5 a GND no transmissor de teste antes de reiniciar. |

As entradas usam pull-up interno. Faça e altere as ligações com as placas desligadas. A UART0 usa PTE20/PTE21 nesta aula e opera a 115200 baud, 8N1. Os cabos OpenSDA servem para gravar e alimentar. Os LEDs mostram o estado do teste.

Na bancada, usamos uma protoboard e um jumper aterrado como contato momentâneo. No CT1 e no CT3, os dois D2 ficam na mesma fileira, do mesmo lado da canaleta. No CT2, cada D2 fica em uma fileira independente. Para acionar, encoste a ponta livre do jumper na fileira correspondente por cerca de meio segundo e retire. O GND continua comum às duas placas.

| LED | Estado |
| --- | --- |
| Apagado | Espera pelo botão |
| Verde | Turno TX com canal livre ou ainda em escuta inicial |
| Vermelho | Envio adiado por canal ocupado |
| Azul | Turno RX sem resultado recente |
| Ciano (azul + verde) | Quadro válido em RX |
| Magenta (azul + vermelho) | Quadro inválido em RX |

Abra esta pasta no PlatformIO. Compile com `pio run`. Conecte uma placa por vez ao gravar com `pio run -t upload`. As duas recebem o mesmo firmware. Para identificar A e B, configure D3 antes de ligar.

## 3. Plano de testes

| Caso | Pré-condição | Etapas | Pós-condição e aceitação |
| --- | --- | --- | --- |
| CT1 · Sincronismo | Firmware nos dois dispositivos, papéis A/B, botão compartilhado e D5 aberto. LEDs apagados após reset. | Pressione e solte o botão. Observe o início, a troca aos 5 s e a volta aos 10 s. Pressione novamente durante a segunda metade. | A começa em verde, B em azul ou ciano. Os papéis se invertem aos 5 s e voltam aos 10 s. O novo toque faz A iniciar TX e B iniciar RX. |
| CT2 · Canal ocupado | Configure A nas duas placas, D5 aberto, RX/TX cruzados e um botão separado por placa. As duas aguardam com LEDs apagados. | Acione a primeira placa. Aproximadamente 1 s depois, acione a segunda. Observe as duas durante a sobreposição do primeiro turno TX. | A primeira permanece verde enquanto a segunda fica vermelha e segura o envio ao ouvir os bytes da primeira. A segunda pode retomar quando houver silêncio por 250 ms dentro de um turno TX. Em seguida repita CT1 na configuração A/B. |
| CT3 · Integridade | Papéis A/B, botão compartilhado e D5 aterrado só em A. LEDs apagados após reset. | Aperte o botão e veja o LED de B ao longo dos primeiros 5 s. A envia, a cada 1,2 s, um quadro válido, um com texto alterado e CRC original, um sem o fim do quadro e volta ao válido. | B indica ciano para o válido, magenta para a alteração de mesmo tamanho e magenta após o timeout do quadro incompleto. O ciano reaparece após a recuperação. Retire o jumper de teste com a placa desligada e repita CT1 e CT2 sem injeção. |

## 4. Testes automatizados e evidências

Com GCC no PATH, os comandos abaixo compilam a mesma lógica de protocolo usada no firmware. Você pode executar um requisito isolado ou a regressão completa.

```powershell
gcc -std=c11 -Wall -Wextra -Werror -pedantic -I src tests/protocol_test.c src/protocol.c -o protocol_test.exe
.\protocol_test.exe sync
.\protocol_test.exe collision
.\protocol_test.exe integrity
.\protocol_test.exe
```

Os três casos e a regressão passaram no computador. [Log dos testes com GCC](results/testes-host.txt)

O firmware compilou para a FRDM-KL25Z com Zephyr 4.2.0. [Log de compilação](results/build.txt)

### Resultados de bancada · 02/12/2026

| Caso | Resultado observado nas duas FRDM-KL25Z | Evidência |
| --- | --- | --- |
| CT1 · Sincronismo | Após o contato, A iniciou em verde e B em azul. As placas trocaram TX/RX após cerca de 5 s e voltaram aos papéis iniciais após cerca de 10 s. | [Vídeo](results/ct1-sincronismo.mp4) · [Quadros](results/ct1-sincronismo-quadros.jpg) |
| CT2 · Canal ocupado | Durante a sobreposição, A ficou verde e B ficou vermelha, indicando adiamento. B depois ficou verde enquanto A recebia. O vermelho voltou a aparecer em uma segunda sobreposição. | [Vídeo](results/ct2-colisao.mp4) · [Quadros](results/ct2-colisao-quadros.jpg) |
| CT3 · Integridade | B mostrou ciano, dois pulsos magenta e voltou ao ciano. A sequência confirma a sinalização de aceitação, rejeição e recuperação prevista no firmware. | [Vídeo](results/ct3-integridade.mp4) · [Quadros](results/ct3-integridade-quadros.jpg) |

O [registro detalhado](results/README.md) relaciona os tempos dos vídeos aos estados dos LEDs. O novo toque para ressincronizar no CT1 e a repetição de CT1 e CT2 após retirar o jumper de falhas do CT3 ficaram sem registro específico nos clipes. A regressão automatizada passou no computador.

## Evidências da Aula 10

Os [logs da Aula 10](docs/evidence/) e os [diagramas de sequência](docs/sequence-diagrams/) registram a atividade anterior.
