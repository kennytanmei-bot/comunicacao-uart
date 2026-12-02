# Evidências · Aula 12

**Bancada em 02/12/2026.** Duas FRDM-KL25Z com o firmware da Aula 12, UART cruzada, GND comum e acionamento por jumper na protoboard. Os tempos abaixo são posições aproximadas nos vídeos. As cores dos LEDs representam os estados descritos no [README do projeto](../README.md#2-montagem-e-firmware).

## CT1 · Sincronismo por botão

A placa A está à esquerda e a B à direita. Após o contato compartilhado, aos **3,90 s**, A está verde e B azul. Aos **9,20 s**, A está ciano e B verde. Aos **14,00 s**, A volta ao verde e B ao azul. O clipe registra o início, a primeira troca e a volta aos turnos iniciais. O novo toque durante o turno de B fica sem registro específico neste clipe.

[Vídeo original 35326.mp4](ct1-sincronismo.mp4)

![Quadros do CT1 mostrando A e B alternando transmissão e recepção](ct1-sincronismo-quadros.jpg)

## CT2 · Canal ocupado

A placa A aparece em cima e a B embaixo. Após os acionamentos separados, aos **7,40 s**, A está verde e B vermelha. Aos **8,90 s**, B está verde e A ciano. Aos **17,40 s**, o vídeo registra novamente A verde e B vermelha. Pelo significado das cores no firmware, B adiou o envio durante a sobreposição e depois conseguiu transmitir.

[Vídeo original 35327.mp4](ct2-colisao.mp4)

![Quadros do CT2 mostrando a indicação de canal ocupado, a retomada e a segunda sobreposição](ct2-colisao-quadros.jpg)

## CT3 · Verificação de integridade

A placa A aparece em cima e a B embaixo. O LED de B muda de cor nos primeiros cinco segundos do vídeo.

| Tempo no vídeo | LED de B | Interpretação pela sequência do firmware |
| --- | --- | --- |
| 1,50 s | Ciano | Quadro válido aceito. |
| 2,60 s | Magenta | Quadro de mesmo tamanho e conteúdo alterado rejeitado pelo CRC. |
| 3,90 s | Magenta | Quadro incompleto rejeitado após o tempo limite. |
| 4,75 s | Ciano | Recepção recuperada com um novo quadro válido. |

O LED também aparece azul entre os pulsos. A gravação registra a indicação visual. A identificação de cada falha segue a ordem de injeção do código e a conferência de CRC, comprimento e tempo limite está no teste automatizado.

[Vídeo original 35328.mp4](ct3-integridade.mp4)

![Quadros do CT3 mostrando aceitação, duas rejeições e recuperação](ct3-integridade-quadros.jpg)

## Regressão e compilação

| Item | Resultado |
| --- | --- |
| Regressão no computador | CT1, CT2 e CT3 passaram individualmente e na execução conjunta. [Log com GCC](testes-host.txt) |
| Regressão de bancada | O CT2 registra duas sobreposições na mesma sessão. A repetição de CT1 e CT2 após retirar o jumper de falhas do CT3 fica sem gravação específica. |
| Compilação | Firmware gerado pelo PlatformIO para a FRDM-KL25Z. [Log de compilação](build.txt) |
