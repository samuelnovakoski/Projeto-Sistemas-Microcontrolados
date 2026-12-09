# Controle de Chassi 4WD com Joystick

## Sobre o projeto

Projeto desenvolvido para a disciplina de Microcontroladores, com o objetivo de implementar o controle remoto de um veículo 4WD (quatro rodas) utilizando um joystick microcontrolado.

O sistema utiliza dois kits de microcontroladores MSP430, comunicação Bluetooth via UART e controle dos motores por sinais PWM, permitindo controlar a aceleração e a direção do veículo por meio do joystick.

## Repositório

Este repositório será utilizado para armazenar os códigos-fonte, documentações e demais arquivos relacionados ao desenvolvimento do projeto.

Estrutura sugerida (ajuste os nomes conforme as pastas reais):

```
/chassi/main.c      -> código gravado no kit do chassi
/joystick/main.c    -> código gravado no kit do joystick
README.md           -> este documento
```

## Equipe

*Em desenvolvimento.*

---

## Sumário

1. [Visão geral](#1-visão-geral)
2. [Requisitos do projeto × implementação](#2-requisitos-do-projeto--implementação)
3. [Código do chassi](#3-código-do-chassi)
4. [Código do joystick](#4-código-do-joystick)
5. [Como a comunicação funciona](#5-como-a-comunicação-funciona)
6. [Conexões e pinagem](#6-conexões-e-pinagem)
7. [Testes e troubleshooting](#7-testes-e-troubleshooting)
8. [Pontos de atenção](#8-pontos-de-atenção)

---

## 1. Visão geral

São **dois programas independentes**, gravados em **duas placas MSP430G2553 (LaunchPad)** diferentes. Eles não compartilham variáveis nem funções: o único elo entre eles é o fio serial (Bluetooth), por onde passam bytes.

```
        KIT DO JOYSTICK                                        KIT DO CHASSI
┌────────────────────────────┐                      ┌────────────────────────────┐
│ Joystick (X, Y) -> ADC10   │                      │ UART RX (interrupção)      │
│ Botão (liga/desliga)       │                      │   -> máquina de estados    │
│ Monta o pacote de 5 bytes  │                      │ Média móvel (aceleração    │
│ UART TX                    │                      │   e direção)               │
└────────────┬───────────────┘                      │ Mistura esquerda/direita   │
             │ P1.2 (TX)                            │ PWM (Timer1_A) -> L298N    │
         [HC-05 master] ~~~~ Bluetooth ~~~~ [HC-05 slave]                       │
                                                    └─────────────▲──────────────┘
                                                                  │ P1.1 (RX)
```

Fluxo resumido:

1. O joystick lê os dois eixos (ADC10) e o botão, e a cada ~20 ms envia um **pacote de 5 bytes**.
2. O Bluetooth transporta os bytes sem alterá-los (os dois HC-05 se comportam como um "fio sem fio").
3. O chassi monta o pacote byte a byte, confere o checksum, suaviza aceleração e direção com média móvel e gera os PWMs dos motores.
4. Se o chassi ficar ~300 ms sem receber um pacote válido, ele para sozinho.

**Configuração de clock (os dois kits):** DCO calibrado em **1 MHz**, com MCLK = SMCLK = 1 MHz. Todos os cálculos de timers, ADC e UART deste documento partem desse valor.

---

## 2. Requisitos do projeto × implementação

Esta tabela mostra de onde vem cada parte do código. A ideia é deixar claro que **nenhuma função foi criada sem um motivo ligado aos requisitos**.

### Requisitos da atividade

| Requisito | Pontos | Onde está no código |
|---|---|---|
| Leitura dos sinais analógicos do joystick usando o ADC10 | 1,5 | Joystick: `ini_adc10`, `ini_t0`, `RTI_ADC10` |
| Protocolo para envio dos dados ao chassi via UART–Bluetooth | 1,0 | Joystick: `envia_pacote`, `envia_char`. Chassi: `RTI_UART_RX` |
| Push-button para ligar/desligar joystick e veículo | 0,5 | Joystick: `ler_botao` (envia `st`). Chassi: `rx_on` |
| Geração de PWM para os motores (pontes H) | 1,0 | Chassi: `ini_t1PWM`, `motor_esq`, `motor_dir` |
| Leitura dos comandos recebidos da UART/Bluetooth | parte de 2,0 | Chassi: `ini_UART`, `RTI_UART_RX` |
| Aceleração suave (média móvel), proporcional ao deslocamento | 1,0 | Chassi: `main` (`buf_acel`, `soma_acel`) |
| Direção suave (média móvel), proporcional ao deslocamento | 1,0 | Chassi: `main` (`buf_dir`, `soma_dir`) |
| Configuração das UARTs dos dois kits com um par de módulos Bluetooth | 1,5 | `ini_UART` nos dois kits + configuração AT dos HC-05 |
| Integração / funcionamento do sistema | 2,5 | Protocolo comum, mesmo baud rate, pinagem da seção 6 |

### Classificação de cada elemento do código

Alguns itens não aparecem literalmente no enunciado, mas existem para que um requisito funcione ou para segurança. Eles estão marcados abaixo.

| Elemento | Tipo | Justificativa |
|---|---|---|
| `ini_ucon` | Suporte | Define o clock que alimenta timers, ADC e UART |
| `ini_t0` (chassi) | Suporte ao requisito de média móvel | A média só é previsível se atualizada em intervalo fixo |
| `ini_t1PWM`, `motor_esq`, `motor_dir` | **Requisito direto** | PWM e direção para as pontes H |
| `ini_UART`, `RTI_UART_RX` | **Requisito direto** | Receber e interpretar os comandos |
| Média móvel de aceleração e de direção | **Requisito direto** | Pedido explicitamente no enunciado |
| Mistura diferencial (`acel ± dir`) | Necessário | É como duas grandezas (aceleração e direção) viram dois motores |
| Zona morta | Suporte ao requisito | Sem ela, o ruído do potenciômetro faz o carro andar sozinho |
| Cabeçalho `0xAA` e checksum | Suporte ao requisito de protocolo | Sincronização e detecção de pacote corrompido |
| Failsafe (timeout de ~300 ms) | Segurança | Se o Bluetooth cair, o carro não pode continuar andando |
| LPM0 (CPU dormindo entre ticks) | Otimização opcional | Reduz consumo; pode ser removido sem afetar a função |
| Calibração do centro (joystick) | Suporte ao requisito de ADC | Cada potenciômetro tem um centro um pouco diferente |
| `ler_botao` com debounce | **Requisito direto** | Botão mecânico gera ruído ao ser apertado |

---

## 3. Código do chassi

Kit que **recebe** o pacote, suaviza os comandos e aciona os motores.

### 3.1 Variáveis globais e protótipos

```c
volatile unsigned char rx_x = 128;
volatile unsigned char rx_y = 128;
volatile unsigned char rx_on = 0;
volatile unsigned char timeout = 0;
volatile unsigned char tick_20ms = 0;

int buf_acel[8];
int buf_dir[8];
int soma_acel = 0;
int soma_dir = 0;
unsigned char idx = 0;
```

| Variável | Função |
|---|---|
| `rx_x` | Direção recebida (0 a 255, centro = 128) |
| `rx_y` | Aceleração recebida (0 a 255, centro = 128) |
| `rx_on` | 1 = ligado, 0 = desligado (vem do botão do joystick) |
| `timeout` | Conta ticks de 20 ms desde o último pacote **válido** |
| `tick_20ms` | Flag: "passaram 20 ms" |
| `buf_acel[8]`, `buf_dir[8]` | Últimas 8 amostras de cada sinal (vetor circular) |
| `soma_acel`, `soma_dir` | Soma das 8 amostras (evita somar o vetor inteiro a cada tick) |
| `idx` | Posição atual do vetor circular |

**Por que `volatile`:** `rx_x`, `rx_y`, `rx_on`, `timeout` e `tick_20ms` são escritas dentro de interrupções e lidas no `main`. Sem `volatile`, o compilador pode guardar o valor num registrador e o `main` nunca enxergaria a mudança. Os vetores da média móvel só são usados no `main`, então não precisam.

**Por que 8 amostras:** 8 × 20 ms = 160 ms de rampa. É suave o suficiente para não dar "tranco" e rápido o bastante para o carro responder. Além disso, dividir por 8 é barato para o MSP430.

### 3.2 Clock — `ini_ucon`

```c
void ini_ucon(void){
  WDTCTL = WDTPW + WDTHOLD;
  DCOCTL = CALDCO_1MHZ;
  BCSCTL1 = CALBC1_1MHZ;
  BCSCTL2 = 0;
  BCSCTL3 = 0;
  __enable_interrupt();
}
```

| Linha | Motivo |
|---|---|
| `WDTCTL = WDTPW + WDTHOLD` | Para o watchdog; senão o chip reinicia sozinho |
| `DCOCTL = CALDCO_1MHZ` e `BCSCTL1 = CALBC1_1MHZ` | Constantes de calibração de fábrica que ajustam o DCO para 1 MHz |
| `BCSCTL2 = 0` | SMCLK sem divisor: **SMCLK = 1 MHz** |
| `BCSCTL3 = 0` | Não usamos cristal externo |
| `__enable_interrupt()` | Habilita interrupções globalmente |

**Por que 1 MHz e não 16 MHz:** a corrente ativa de um MSP430 cresce aproximadamente de forma proporcional à frequência. Neste projeto a CPU faz poucas contas a cada 20 ms (duas médias, uma mistura e duas atribuições de CCR), então a CPU fica ociosa na maior parte do tempo, mesmo a 1 MHz. O critério foi **escolher o menor clock calibrado que atende o periférico mais exigente com folga**: UART a 9600 baud (divisor 104, erro baixo), PWM de 256 níveis e base de tempo de 20 ms.

### 3.3 Pinos — `ini_p1_p2`

```c
void ini_p1_p2(void){
  P1DIR |= BIT4 + BIT5 + BIT6 + BIT7;
  P1OUT &= ~(BIT4 + BIT5 + BIT6 + BIT7);

  P2DIR |= BIT1 + BIT4;
  P2SEL |= BIT1 + BIT4;

  P1SEL |= BIT1 + BIT2;
  P1SEL2 |= BIT1 + BIT2;
}
```

Cada lado do chassi (2 motores em paralelo) usa **1 canal da ponte H**, que precisa de 1 pino de PWM (velocidade) e 2 de direção.

| Função | Pino | Configuração |
|---|---|---|
| PWM esquerdo (TA1.1) | P2.1 | saída + `P2SEL` (função do timer) |
| PWM direito (TA1.2) | P2.4 | saída + `P2SEL` (função do timer) |
| Direção esquerda (IN1 / IN2) | P1.4 / P1.5 | saída digital, começam em 0 (motores parados) |
| Direção direita (IN3 / IN4) | P1.6 / P1.7 | saída digital, começam em 0 |
| UART RXD / TXD | P1.1 / P1.2 | `P1SEL` + `P1SEL2` |

### 3.4 Timer0 — base de tempo de 20 ms — `ini_t0`

```c
void ini_t0(void){
  TA0CTL = TASSEL1 + ID0 + ID1 + MC0 + TACLR;
  TA0CCR0 = 2499;
  TA0CCTL0 = CCIE;
}
```

**Requisito atendido:** média móvel (aceleração e direção) com intervalo fixo.

**Por que existe:** se a média móvel rodasse a cada pacote recebido, a suavização dependeria da taxa de envio do outro kit. Com um timer, a média é atualizada em intervalos exatos.

**Conta:**

- SMCLK = 1 MHz; `ID0 + ID1` divide por 8, então o timer conta a **125 kHz**
- 20 ms × 125 kHz = 2500 contagens, então `TA0CCR0 = 2500 - 1 = 2499`
- `TASSEL1` = SMCLK, `MC0` = modo up (conta de 0 até CCR0 e recomeça), `TACLR` zera o contador
- `CCIE` habilita a interrupção quando o contador chega em CCR0

### 3.5 Timer1 — PWM dos motores — `ini_t1PWM`

```c
void ini_t1PWM(void){
  TA1CTL = TASSEL1 + MC0 + TACLR;
  TA1CCR0 = 255;
  TA1CCTL1 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA1CCTL2 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA1CCR1 = 0;
  TA1CCR2 = 0;
}
```

**Requisito atendido:** geração de sinais PWM para os motores, acionados por módulos ponte H.

**Por que 2 canais:** esquerda e direita precisam de velocidades independentes, é isso que permite fazer curvas por diferença de velocidade. O Timer1_A tem os canais CCR1 e CCR2, que saem em P2.1 e P2.4.

**Conta:**

- Sem divisor, o timer conta a 1 MHz
- `TA1CCR0 = 255` dá um período de 256 contagens, ou seja, 1 MHz / 256 ≈ **3,9 kHz**
- Como o período é 256 e a velocidade vai de 0 a 255, **o duty é igual à velocidade**: `TA1CCR1 = velocidade`, sem nenhuma conta extra
- `OUTMOD0 + OUTMOD1 + OUTMOD2` = modo 7 (reset/set): a saída fica em 1 de 0 até CCRx e em 0 de CCRx até CCR0

**Observação:** 3,9 kHz está na faixa audível e alguns motores "chiam". Se incomodar, use `TA1CCR0 = 127` (≈ 7,8 kHz, 128 níveis) e troque `TA1CCR1 = vel` por `TA1CCR1 = vel >> 1` (idem para o CCR2).

### 3.6 UART — `ini_UART`

```c
void ini_UART(void){
  UCA0CTL1 = UCSSEL1 + UCSWRST;
  UCA0BR0 = 104;
  UCA0BR1 = 0;
  UCA0MCTL = UCBRS0;
  UCA0CTL1 &= ~UCSWRST;
  IE2 = UCA0RXIE;
}
```

**Requisito atendido:** configuração da interface UART do kit do chassi (módulo Bluetooth).

**Conta (baud rate 9600):**

- `UCSSEL1`: fonte de clock = SMCLK (1 MHz)
- 1 000 000 / 9600 = 104,17, então `UCA0BR0 = 104` e `UCA0BR1 = 0`
- `UCBRS0` (modulação = 1) compensa a parte fracionária (0,17). Os valores 104 / UCBRS = 1 / UCBRF = 0 vêm da tabela de baud rates do User's Guide (SLAU144) para 1 MHz e 9600
- Padrão 8N1: como `UCA0CTL0` não é alterado, fica 8 bits, sem paridade, 1 stop bit
- `UCSWRST` mantém a USCI em reset durante a configuração; é limpo no final
- `IE2 = UCA0RXIE` gera interrupção a cada byte recebido (só recebemos, então não habilitamos a de TX)

### 3.7 ISR da UART — leitura do protocolo — `RTI_UART_RX`

```c
#pragma vector=USCIAB0RX_VECTOR
__interrupt void RTI_UART_RX(void){

  static unsigned char estado = 0;
  static unsigned char x, y, st;
  unsigned char b = UCA0RXBUF;

  switch(estado){
    case 0:
      if(b == 0xAA){
        estado = 1;
      }
      break;
    case 1:
      x = b;
      estado = 2;
      break;
    case 2:
      y = b;
      estado = 3;
      break;
    case 3:
      st = b;
      estado = 4;
      break;
    case 4:
      if(b == (x ^ y ^ st)){
        rx_x = x;
        rx_y = y;
        rx_on = st;
        timeout = 0;
      }
      estado = 0;
      break;
  }
}
```

**Requisito atendido:** leitura dos comandos recebidos da UART/Bluetooth.

Os bytes chegam um por vez, então uma **máquina de estados** monta o pacote:

| Estado | O que faz |
|---|---|
| 0 | Ignora tudo até aparecer `0xAA` (cabeçalho) |
| 1 | Guarda X |
| 2 | Guarda Y |
| 3 | Guarda o status (botão) |
| 4 | Recalcula `x ^ y ^ st` e compara com o byte recebido. Se bater, atualiza `rx_x`, `rx_y`, `rx_on` e zera `timeout`. Em qualquer caso volta ao estado 0 |

Pontos importantes:

- As variáveis `estado`, `x`, `y`, `st` são `static`: mantêm o valor entre uma chamada da interrupção e a próxima.
- Os valores públicos (`rx_x`, `rx_y`, `rx_on`) **só são atualizados com pacote íntegro**. Um pacote corrompido nunca chega ao motor.
- `timeout` só zera com pacote **válido**: é isso que indica "comunicação viva".
- Ler `UCA0RXBUF` já limpa a flag de recepção, então não é preciso limpá-la manualmente.
- A ISR **não acorda a CPU**: não há nada para o `main` fazer a cada byte. Ele usa os dados no próximo tick de 20 ms.
- O comparador é `==` (comparação). Um `=` aqui (atribuição) compila sem aviso, mas faz o `if` sempre verdadeiro e destrói a sincronização.

Detalhes do protocolo (por que `0xAA`, como o checksum funciona) estão na [seção 5](#5-como-a-comunicação-funciona).

### 3.8 ISR do Timer0 — o "relógio" de 20 ms — `RTI_T0`

```c
#pragma vector=TIMER0_A0_VECTOR
__interrupt void RTI_T0(void){
  tick_20ms = 1;
  if(timeout < 255){
    timeout++;
  }
  __bic_SR_register_on_exit(LPM0_bits);
}
```

- `tick_20ms = 1` só **sinaliza** que passou o tempo. O trabalho pesado fica no `main`, para a interrupção ser curta.
- `timeout++` conta quanto tempo passou sem pacote válido (a trava em 255 evita estouro do `unsigned char`).
- `__bic_SR_register_on_exit(LPM0_bits)` limpa os bits de baixo consumo do registrador de status que foi salvo na pilha. Ao sair da interrupção, a CPU volta **acordada** e o `main` continua de onde dormiu.

### 3.9 Funções dos motores — `motor_esq` e `motor_dir`

```c
void motor_esq(int vel){
  if(vel >= 0){
    P1OUT |= BIT4;
    P1OUT &= ~BIT5;
  } else {
    P1OUT &= ~BIT4;
    P1OUT |= BIT5;
    vel = -vel;
  }
  TA1CCR1 = vel;
}

void motor_dir(int vel){
  if(vel >= 0){
    P1OUT |= BIT6;
    P1OUT &= ~BIT7;
  } else {
    P1OUT &= ~BIT6;
    P1OUT |= BIT7;
    vel = -vel;
  }
  TA1CCR2 = vel;
}
```

**Requisito atendido:** PWM para os motores, via ponte H.

A velocidade vai de **-255 a 255**:

- O **sinal** define a direção (pinos IN1/IN2 ou IN3/IN4 da ponte H): positivo = frente, negativo = ré.
- O **módulo** vira o duty do PWM. Como `TA1CCR0 = 255`, o valor entra direto no CCR.

| IN1 / IN2 (ou IN3 / IN4) | Resultado |
|---|---|
| 1 / 0 | Frente |
| 0 / 1 | Ré |

### 3.10 `main` — média móvel e mistura dos motores

```c
int main(void)
{
  int acel, dir, esq, dire;

  ini_ucon();
  ini_p1_p2();
  ini_t0();
  ini_t1PWM();
  ini_UART();

  while(1)
  {
    __bis_SR_register(LPM0_bits + GIE);

    if(tick_20ms){
      tick_20ms = 0;

      if(rx_on == 0 || timeout > 15){
        for(idx = 0; idx < 8; idx++){
          buf_acel[idx] = 0;
          buf_dir[idx] = 0;
        }
        soma_acel = 0;
        soma_dir = 0;
        idx = 0;
        motor_esq(0);
        motor_dir(0);
      } else {
        acel = ((int)rx_y - 128) * 2;
        dir = ((int)rx_x - 128) * 2;

        if(acel > 255) acel = 255;
        if(acel < -255) acel = -255;
        if(dir > 255) dir = 255;
        if(dir < -255) dir = -255;

        if(acel > -10 && acel < 10) acel = 0;
        if(dir > -10 && dir < 10) dir = 0;

        soma_acel -= buf_acel[idx];
        buf_acel[idx] = acel;
        soma_acel += acel;
        acel = soma_acel / 8;

        soma_dir -= buf_dir[idx];
        buf_dir[idx] = dir;
        soma_dir += dir;
        dir = soma_dir / 8;

        idx++;
        if(idx >= 8) idx = 0;

        esq = acel + dir;
        dire = acel - dir;

        if(esq > 255) esq = 255;
        if(esq < -255) esq = -255;
        if(dire > 255) dire = 255;
        if(dire < -255) dire = -255;

        motor_esq(esq);
        motor_dir(dire);
      }
    }
  }
}
```

Passo a passo:

**1. Dormir em LPM0.** No início de cada volta, `__bis_SR_register(LPM0_bits + GIE)` para a CPU. O SMCLK continua ativo, então timers e UART seguem funcionando. A ISR do Timer0 acorda a CPU a cada 20 ms. O `GIE` vai junto para garantir que as interrupções estejam habilitadas ao dormir. *(Otimização de consumo; não é requisito.)*

**2. Conferir o tick.** A CPU também pode acordar por outro motivo; a flag `tick_20ms` garante que o trabalho só rode no tick de 20 ms, ou seja, a média móvel sempre roda em intervalo fixo.

**3. Failsafe / desligado.** Se `rx_on == 0` ou `timeout > 15` (cerca de 300 ms sem pacote válido), zera os buffers e para os motores. Zerar os buffers é importante: ao religar, a aceleração parte do zero e não de um valor antigo. *(Segurança: se o Bluetooth cair, o carro para sozinho.)*

**4. Centralizar.** O joystick manda 0 a 255 com centro em 128. Fazendo `(valor - 128) * 2`, obtemos aproximadamente -256 a +254, a faixa de velocidade com sinal. Depois, os `if` limitam o resultado a ±255.

**5. Zona morta (±10).** O potenciômetro nunca fica exatamente no centro. Sem zona morta, o carro "anda sozinho" por ruído. Como a escala foi multiplicada por 2, ±10 equivale a ±5 no valor bruto de 0 a 255.

**6. Média móvel de 8 amostras** (8 × 20 ms = 160 ms), uma para aceleração e outra para direção, como o enunciado exige. Em vez de somar as 8 amostras a cada tick, a soma é atualizada: subtrai a amostra mais antiga, adiciona a nova e divide por 8. Isso dá aceleração e direção suaves e proporcionais ao deslocamento do joystick.

Exemplo: joystick empurrado para frente com `rx_y = 200`. Então `acel = (200 - 128) * 2 = 144`. A cada tick entra uma amostra de 144 e a média sobe 18 por vez (144 / 8), chegando em 144 após 8 ticks (160 ms): **rampa suave de aceleração**.

**7. Mistura diferencial.** `esquerda = acel + dir` e `direita = acel - dir`:

- Joystick só para frente: `dir = 0`, os dois lados andam iguais.
- Joystick para frente e para o lado: um lado acelera e o outro desacelera, e o carro faz a curva.
- O resultado é limitado a ±255 antes de ir para `motor_esq` e `motor_dir`.

> O sentido da curva depende de como o joystick foi montado. Se o carro curvar para o lado oposto ao do joystick, troque `acel + dir` e `acel - dir` entre si.

---

## 4. Código do joystick

Kit que **lê** o joystick e o botão e **envia** o pacote. Todos os requisitos da parte "JOYSTICK microcontrolado" (3,0 pontos) estão aqui.

### 4.1 Variáveis globais e protótipos

```c
volatile unsigned int ADC_data_vector[48];
volatile unsigned int media_x = 512;
volatile unsigned int media_y = 512;
volatile unsigned char novo = 0;

unsigned char ligado = 0;
unsigned char bot_estavel = 1;
unsigned char bot_cont = 0;
unsigned char calibrado = 0;
int cx = 128;
int cy = 128;
```

| Variável | Função |
|---|---|
| `ADC_data_vector[48]` | Destino do DTC: 48 conversões por bloco (8 voltas × 6 canais) |
| `media_x`, `media_y` | Média de 8 amostras de cada eixo (0 a 1023), calculada na ISR |
| `novo` | Flag: "chegou um bloco novo de dados" |
| `ligado` | Estado liga/desliga (alternado pelo botão). Começa desligado |
| `bot_estavel`, `bot_cont` | Estado filtrado do botão e contador do debounce |
| `calibrado`, `cx`, `cy` | Controle e valores da calibração do centro |

`ADC_data_vector`, `media_x`, `media_y` e `novo` são `volatile` porque são alterados fora do fluxo normal do `main` (o DTC escreve no vetor sem a CPU, e a ISR escreve nas outras).

### 4.2 Clock — `ini_ucon`

Igual ao do chassi: DCO calibrado em 1 MHz, SMCLK = 1 MHz. O que precisa coincidir entre os dois kits é o **baud rate**, não o clock, mas usar o mesmo valor deixa os registradores da UART idênticos.

A linha `BCSCTL3 = LFXT1S1` seleciona o VLO como fonte do ACLK. O ACLK **não é usado** neste projeto, então a linha não tem efeito prático (veio do código original).

### 4.3 Pinos — `ini_p1_p2`

```c
void ini_p1_p2(void){
  P1DIR = BIT0 + BIT6 + BIT7;
  P1OUT = 0;

  P2DIR = 0xFF & ~BIT0;
  P2REN = BIT0;
  P2OUT = BIT0;

  P1SEL |= BIT1 + BIT2;
  P1SEL2 |= BIT1 + BIT2;
}
```

| Pino | Função | Configuração |
|---|---|---|
| P1.4 (A4) | Eixo X do joystick (direção) | entrada analógica (`ADC10AE0`, em `ini_adc10`) |
| P1.5 (A5) | Eixo Y do joystick (aceleração) | entrada analógica (`ADC10AE0`) |
| P2.0 | Botão (SW do joystick) | entrada com **pull-up interno** (`P2REN` + `P2OUT`) |
| P1.0 | LED vermelho da placa | saída; acende quando `ligado = 1` |
| P1.1 / P1.2 | UART RXD / TXD | `P1SEL` + `P1SEL2` |

**Por que pull-up interno:** `P2REN = BIT0` ativa o resistor e `P2OUT = BIT0` escolhe pull-**up**. O pino fica em 1 sem apertar e vai a 0 quando o botão encosta no GND. Não precisa de resistor externo.

### 4.4 Timer0 — gatilho do ADC — `ini_t0`

```c
void ini_t0(void){
  TA0CTL = TASSEL1 + MC0 + TACLR;
  TA0CCTL1 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA0CCR0 = 416;
  TA0CCR1 = 208;
}
```

**Requisito atendido:** leitura dos sinais analógicos do joystick com o ADC10.

**Por que existe:** o Timer0 gera um sinal PWM interno (TA0.1) que **dispara cada conversão por hardware**, sem a CPU participar.

**Conta:**

- SMCLK = 1 MHz, sem divisor
- `TA0CCR0 = 416` dá um período de 417 contagens, ou seja, 1 MHz / 417 ≈ **2,4 kHz** (uma conversão a cada ~417 µs)
- `TA0CCR1 = 208` dá duty ≈ 50%. Para o ADC só importa a **borda de subida**, que acontece uma vez por período
- `OUTMOD0 + OUTMOD1 + OUTMOD2` = modo 7 (reset/set)
- O sinal não sai em nenhum pino: ele é roteado internamente para o ADC10

### 4.5 ADC10 + DTC — `ini_adc10`

```c
void ini_adc10(void){
  ADC10CTL0 = ADC10SHT0 + ADC10ON + ADC10IE;
  ADC10CTL1 = INCH0 + INCH2 + SHS0 + ADC10SSEL0 + ADC10SSEL1 + ADC10DIV0 + ADC10DIV1 + CONSEQ0 + CONSEQ1;
  ADC10AE0 = BIT4 + BIT5;

  ADC10DTC0 = ADC10CT;
  ADC10DTC1 = 48;
  ADC10SA = (unsigned int)ADC_data_vector;
  ADC10CTL0 |= ENC;
}
```

**Requisito atendido:** leitura dos sinais analógicos (eixos X e Y) com o ADC10.

**`ADC10CTL0`**

| Bit | Motivo |
|---|---|
| `ADC10SHT0` | Tempo de amostragem de 8 ciclos de ADC10CLK |
| `ADC10ON` | Liga o núcleo do conversor |
| `ADC10IE` | Interrupção ao final de cada bloco de 48 conversões |
| (`SREF` = 0, padrão) | VR+ = VCC e VR- = GND: o fundo de escala é a tensão de alimentação |
| (`MSC` = 0, padrão) | Uma conversão por borda do gatilho |

**`ADC10CTL1`**

| Bits | Valor | Motivo |
|---|---|---|
| `INCH0 + INCH2` | canal 5 | Maior canal da sequência (A5) |
| `SHS0` | gatilho = TA0.OUT1 | O Timer0 dispara cada conversão |
| `ADC10SSEL0 + ADC10SSEL1` | SMCLK | Fonte de clock do ADC |
| `ADC10DIV0 + ADC10DIV1` | divide por 4 | ADC10CLK = 1 MHz / 4 = 250 kHz (ver [pontos de atenção](#8-pontos-de-atenção)) |
| `CONSEQ0 + CONSEQ1` | sequência de canais repetida | Converte A5, A4, A3, A2, A1, A0 e recomeça |

**Por que a sequência tem 6 canais:** no modo sequência, o ADC10 converte do canal `INCH` **descendo até A0**. Escolhendo A5 como maior canal, cada volta tem 6 conversões (A5, A4, A3, A2, A1, A0). Só A5 (Y) e A4 (X) interessam; os outros 4 são convertidos e descartados.

**Tempo de amostragem (conta do professor):** `t_sample > (Rs + 2 kΩ) × 7,625 × 27 pF`. Para um potenciômetro de 10 kΩ, `t_sample > 2,47 µs`. Com ADC10CLK = 250 kHz (período de 4 µs), 8 ciclos = 32 µs, muito acima do mínimo.

**DTC (Data Transfer Controller):**

| Registrador | Valor | Motivo |
|---|---|---|
| `ADC10DTC0 = ADC10CT` | transferência contínua | Ao completar um bloco, recomeça sozinho do início do vetor |
| `ADC10DTC1 = 48` | 48 transferências por bloco | 8 voltas × 6 canais |
| `ADC10SA` | endereço de `ADC_data_vector` | Onde o DTC grava o primeiro resultado |

O DTC copia cada resultado para a RAM **sem a CPU**, e só gera **uma** interrupção ao completar os 48 valores.

**Duração de um bloco:** 48 conversões a ~2,4 kHz ≈ **20 ms**. É isso que define o ritmo de envio: **cerca de 50 pacotes por segundo**.

**`ADC10AE0 = BIT4 + BIT5`** liga o modo analógico em P1.4 e P1.5 (desliga o buffer digital desses pinos). **`ADC10CTL0 |= ENC`** habilita as conversões e vai por último, porque a maioria dos bits de configuração só pode ser alterada com `ENC = 0`.

### 4.6 ISR do ADC10 — média das amostras — `RTI_ADC10`

```c
#pragma vector=ADC10_VECTOR
__interrupt void RTI_ADC10(void){
  unsigned int soma_x = 0, soma_y = 0;
  unsigned char k;

  for(k = 0; k < 48; k += 6){
    soma_y += ADC_data_vector[k];
    soma_x += ADC_data_vector[k + 1];
  }
  media_x = soma_x >> 3;
  media_y = soma_y >> 3;
  novo = 1;

  __bic_SR_register_on_exit(LPM0_bits);
}
```

Como cada volta tem 6 canais na ordem A5, A4, A3, A2, A1, A0:

- posição `k` (0, 6, 12, ..., 42) contém A5, o eixo **Y**
- posição `k + 1` contém A4, o eixo **X**

São 8 valores de cada eixo; `>> 3` divide por 8, resultando na média (0 a 1023). Isso reduz o ruído do potenciômetro. Depois a ISR avisa o `main` (`novo = 1`) e acorda a CPU.

### 4.7 Funções auxiliares

**`ajusta`: converte a média (10 bits) para 0 a 255 com centro em 128**

```c
unsigned char ajusta(unsigned int media, int centro){
  int r = (int)(media >> 2) - centro + 128;
  if(r < 0) r = 0;
  if(r > 255) r = 255;
  return (unsigned char)r;
}
```

- `media >> 2` reduz de 10 para 8 bits (0 a 1023 vira 0 a 255)
- `- centro + 128` desloca para que a posição de repouso do joystick vire exatamente 128
- Os `if` limitam o resultado ao intervalo de 1 byte

**Calibração (no `main`, na primeira leitura):** `cx = media_x >> 2; cy = media_y >> 2;`. Cada potenciômetro tem um centro um pouco diferente de 512. Medindo o centro **uma vez ao ligar**, o chassi recebe 128 com o joystick solto. **O joystick precisa estar solto ao ligar a placa.**

**`ler_botao`: debounce e liga/desliga**

```c
void ler_botao(void){
  unsigned char atual = (P2IN & BIT0) ? 1 : 0;

  if(atual == bot_estavel){
    bot_cont = 0;
  } else {
    bot_cont++;
    if(bot_cont >= 3){
      bot_estavel = atual;
      bot_cont = 0;
      if(atual == 0){
        ligado ^= 1;
        if(ligado) P1OUT |= BIT0;
        else P1OUT &= ~BIT0;
      }
    }
  }
}
```

**Requisito atendido:** push-button para ligar/desligar o joystick e o veículo.

- Chamada a cada ~20 ms (a cada bloco do ADC).
- O botão só muda de estado depois de **3 leituras seguidas diferentes** (~60 ms). Isso elimina o "quique" do contato mecânico.
- Só a **borda de descida** (apertar, `atual == 0`) alterna o estado: `ligado ^= 1`.
- O LED P1.0 espelha `ligado`.
- O sistema **começa desligado**: o carro só anda depois do primeiro aperto.

### 4.8 UART e protocolo — `ini_UART`, `envia_char`, `envia_pacote`

```c
void ini_UART(void){
  UCA0CTL1 = UCSSEL1 + UCSWRST;
  UCA0BR0 = 104;
  UCA0BR1 = 0;
  UCA0MCTL = UCBRS0;
  UCA0CTL1 &= ~UCSWRST;
}

void envia_char(unsigned char c){
  while(!(IFG2 & UCA0TXIFG));
  UCA0TXBUF = c;
}

void envia_pacote(unsigned char x, unsigned char y, unsigned char st){
  envia_char(0xAA);
  envia_char(x);
  envia_char(y);
  envia_char(st);
  envia_char(x ^ y ^ st);
}
```

**Requisitos atendidos:** protocolo de envio ao chassi (1,0) e configuração da UART do joystick (1,5).

- `ini_UART` é a mesma do chassi (9600, 8N1), mas **sem** `UCA0RXIE`, porque o joystick não recebe nada.
- `envia_char` espera a flag `UCA0TXIFG` (buffer de transmissão livre) antes de escrever. Sem essa espera, o segundo byte sobrescreveria o primeiro e o pacote sairia corrompido. A escrita em `UCA0TXBUF` limpa a flag automaticamente.
- `envia_pacote` chama `envia_char` 5 vezes, **na ordem que a máquina de estados do chassi espera**.

**Tempo:** cada byte tem 10 bits (start + 8 dados + stop). A 9600 baud, 1 byte ≈ 1,04 ms e 1 pacote (5 bytes) ≈ 5,2 ms, que cabe com folga nos 20 ms entre pacotes. A função é bloqueante, o que não é problema aqui porque o joystick não tem outra tarefa urgente.

### 4.9 `main` do joystick

```c
int main(void)
{
  unsigned char x, y, st;

  ini_ucon();
  ini_p1_p2();
  ini_UART();
  ini_adc10();
  ini_t0();

  while(1)
  {
    __bis_SR_register(LPM0_bits + GIE);

    if(novo){
      novo = 0;

      if(!calibrado){
        cx = media_x >> 2;
        cy = media_y >> 2;
        calibrado = 1;
      }

      ler_botao();

      x = ajusta(media_x, cx);
      y = ajusta(media_y, cy);
      st = ligado;

      envia_pacote(x, y, st);
    }
  }
}
```

- **Ordem das inicializações:** o `ini_t0` fica por último. Assim, o primeiro disparo do ADC só acontece com o ADC e a UART já prontos.
- A CPU **dorme em LPM0** até a ISR do ADC10 acordá-la (a cada ~20 ms). Isso é útil num kit alimentado por bateria pequena.
- A cada bloco novo: calibra (só na primeira vez), lê o botão, converte os dois eixos, e envia o pacote com `st = ligado`.

---

## 5. Como a comunicação funciona

### 5.1 Formato do pacote (5 bytes)

| Byte | Conteúdo | Quem produz | Quem consome (chassi) |
|---|---|---|---|
| 0 | `0xAA` (cabeçalho) | `envia_pacote` | estado 0: sincroniza |
| 1 | X (0 a 255, centro 128) → **direção** | `ajusta(media_x, cx)` | estado 1 |
| 2 | Y (0 a 255, centro 128) → **aceleração** | `ajusta(media_y, cy)` | estado 2 |
| 3 | Status (1 = ligado, 0 = desligado) | `ligado` | estado 3 |
| 4 | Checksum = `X ^ Y ^ Status` | `envia_pacote` | estado 4: confere |

### 5.2 Por que existe o cabeçalho `0xAA`

A UART manda bytes soltos, sem nenhuma marcação de "aqui começa uma mensagem". Se o chassi for ligado no meio da transmissão do joystick:

```
... 80 | FF | 01 | 7E | AA | 80 | FF | 01 | 7E | AA | ...
```

Se o chassi começasse a ler pelo `80`, acharia que ele é o X, que `FF` é o Y, e assim por diante: tudo deslocado, e o carro receberia valores errados. O cabeçalho resolve isso: o estado 0 **ignora tudo até aparecer `0xAA`** e só então começa a montar o pacote. Ele sincroniza os dois kits, tanto na primeira vez quanto depois de qualquer byte perdido ou corrompido.

**Por que justamente `0xAA`:** não tem nada de mágico, o importante é que seja **igual nos dois kits**. Mas:

- Em binário é `10101010` (bits alternados): vira uma onda quadrada regular, fácil de reconhecer no osciloscópio
- Não é `0x00` nem `0xFF`, valores que aparecem muito com linha parada, fio solto ou ruído
- `0xAA` e `0x55` são bytes de sincronização muito usados em protocolos

**Limitação:** `0xAA` também pode aparecer dentro dos dados (por exemplo, X = 170). Isso não confunde a máquina de estados, porque nos estados 1, 2 e 3 ela guarda o byte como dado sem olhar se é `0xAA`. O risco é só se um byte for **perdido** no meio do pacote: aí a máquina se desalinha por um pacote, o checksum falha, o pacote é descartado e ela volta ao estado 0, ressincronizando no próximo `0xAA`. Como o joystick manda ~50 pacotes por segundo, perde-se no máximo um pacote.

### 5.3 Como o checksum funciona

O checksum é um "resumo" dos dados, calculado por quem envia e **recalculado** por quem recebe. O operador `^` é o XOR bit a bit: o resultado é 1 quando os bits são diferentes e 0 quando são iguais.

Exemplo com `x = 128`, `y = 200`, `st = 1`:

```
x  = 128 = 0x80 = 1000 0000
y  = 200 = 0xC8 = 1100 1000
        x ^ y   = 0100 1000 = 0x48
st =   1 = 0x01 = 0000 0001
   (x^y) ^ st   = 0100 1001 = 0x49
```

O que sai no fio, em ordem: `0xAA  0x80  0xC8  0x01  0x49`.

No chassi, o estado 4 calcula `0x80 ^ 0xC8 ^ 0x01 = 0x49`, compara com o byte recebido e, se forem iguais, aceita o pacote.

Se algum byte mudar no caminho (ruído do Bluetooth, por exemplo), o checksum calculado não bate com o recebido e o pacote é **descartado**.

**Limitações do XOR** (suficientes para este projeto):

- Se dois bytes errarem no mesmo bit, os erros se cancelam
- Se dois bytes trocarem de ordem (X com Y), o XOR não percebe

### 5.4 Fluxo completo de um pacote

```
JOYSTICK                                                         CHASSI
ADC10 -> media_x, media_y                                        rx_x, rx_y, rx_on
   |                                                                  ^
ajusta() + ler_botao()                                         RTI_UART_RX
   |                                                           (máquina de estados)
envia_pacote()                                                        ^
   |                                                                  |
UCA0TXBUF -> P1.2 -> [HC-05] ~~~ ar ~~~ [HC-05] -> P1.1 -> UCA0RXBUF
```

1. A cada ~20 ms o joystick envia 5 bytes pela UART.
2. Os bytes passam pelo par Bluetooth, que só repassa (o HC-05 se comporta como um fio transparente).
3. Cada byte recebido dispara a ISR `RTI_UART_RX` no chassi.
4. Com pacote íntegro, a ISR copia os valores para `rx_x`, `rx_y`, `rx_on` e zera `timeout`.
5. No próximo tick de 20 ms, o `main` do chassi suaviza, mistura e atualiza os PWMs.

### 5.5 O que precisa ser igual nos dois kits

Como não há memória compartilhada, o "contrato" entre os programas é:

| Item | Valor |
|---|---|
| Baud rate | 9600, 8N1 (os registradores podem diferir se o clock for diferente, mas a taxa real não) |
| Formato | cabeçalho `0xAA`, depois X, Y, status, checksum |
| Checksum | `X ^ Y ^ status` |
| Valores | 0 a 255 com centro em 128; status 1 = ligado |

Se qualquer um desses mudar de um lado só, o chassi descarta os pacotes e para pelo failsafe.

### 5.6 Failsafe

O `timeout` sobe a cada tick de 20 ms e só zera com pacote válido. Passando de 15 ticks (~300 ms sem pacote), o `main` do chassi para os motores e zera os buffers. Dessa forma, se o joystick for desligado ou o Bluetooth cair, **o carro para sozinho**.

### 5.7 Configuração dos módulos HC-05

Um HC-05 em cada kit: o do **joystick como master** e o do **chassi como slave**, pareados entre si e com a UART em 9600.

| Passo | Comando AT |
|---|---|
| Entrar no modo AT | Segurar o botão do módulo ao ligar a alimentação (LED pisca devagar; UART do modo AT a 38400 baud) |
| Slave (chassi) | `AT+ROLE=0` e `AT+ADDR?` para descobrir o endereço |
| Master (joystick) | `AT+ROLE=1`, `AT+CMODE=0` e `AT+BIND=<endereço do slave, com vírgulas>` |
| Mesma senha nos dois | `AT+PSWD=1234` |
| Baud rate dos dois | `AT+UART=9600,0,0` |

Os comandos variam um pouco entre versões do módulo; confira no datasheet do seu. O terminal deve enviar CR+LF no fim de cada comando. Depois de pareados, o LED passa a piscar num padrão diferente (normalmente 2 piscadas a cada ~2 s).

---

## 6. Conexões e pinagem

São **duas placas MSP430 e dois HC-05**, um par em cada lado:

```
LADO JOYSTICK                                           LADO CHASSI
[MSP #1] ── 4 fios ── [HC-05 #1] ~~ar~~ [HC-05 #2] ── 4 fios ── [MSP #2]
```

Os fios existem **só entre cada MSP e o HC-05 do lado dele**. Entre os dois HC-05 não existe fio: é o Bluetooth.

### 6.1 MSP ↔ HC-05 (igual nas duas placas)

TX é "transmite" e RX é "recebe". Um fio sempre liga quem **fala** a quem **ouve**, por isso a ligação é **cruzada**:

| LaunchPad | HC-05 |
|---|---|
| P1.2 (TXD) | RXD |
| P1.1 (RXD) | TXD |
| GND | GND |
| 3V3 ou 5V (confira o seu módulo) | VCC |

Neste projeto só o joystick transmite dados. O P1.1 do joystick e o P1.2 do chassi quase não são usados, mas ficam ligados por simetria.

Se ligar TX com TX e RX com RX, nada chega e nada dá erro: o canal fica mudo. É o erro mais comum.

### 6.2 Placa do joystick

| Pino do MSP | Liga em | Função no código |
|---|---|---|
| P1.4 (A4) | VRx do joystick | Eixo X (direção) |
| P1.5 (A5) | VRy do joystick | Eixo Y (aceleração) |
| P2.0 | SW do joystick | Botão liga/desliga (pull-up interno, ativo em 0) |
| P1.0 | LED vermelho da placa | Acende quando `ligado = 1` |
| P1.2 / P1.1 | RXD / TXD do HC-05 | UART (só TX é usado) |
| GND | GND do joystick e do HC-05 | Referência comum |
| VCC do LaunchPad | + do joystick | Alimentação do joystick |

**Alimente o joystick com o mesmo VCC do LaunchPad (3,3 V).** O ADC usa o VCC como referência, então o sinal do joystick nunca ultrapassa o fundo de escala. Com 5 V, o sinal passaria da tensão máxima do pino e poderia danificá-lo.

### 6.3 Placa do chassi e ponte H L298N

| Pino do LaunchPad | Pino da L298N | Função |
|---|---|---|
| P2.1 (TA1.1) | ENA | PWM dos motores esquerdos |
| P1.4 | IN1 | Esquerda, frente |
| P1.5 | IN2 | Esquerda, ré |
| P1.6 | IN3 | Direita, frente |
| P1.7 | IN4 | Direita, ré |
| P2.4 (TA1.2) | ENB | PWM dos motores direitos |
| P1.1 / P1.2 | TXD / RXD do HC-05 | UART (só RX é usado) |
| GND | GND | **GND comum** |

**Lado de potência da L298N:**

| Borne | Liga em |
|---|---|
| OUT1 e OUT2 | 2 motores da **esquerda**, em paralelo |
| OUT3 e OUT4 | 2 motores da **direita**, em paralelo |
| +12V (ou VS) | Positivo da bateria dos motores |
| GND | Negativo da bateria **e** um GND do LaunchPad |

```
Bateria (+) ──────────► +12V da L298N
Bateria (−) ──┬───────► GND da L298N
              └───────► GND do LaunchPad   (GND comum, obrigatório)
```

### 6.4 Jumpers da L298N

| Jumper | Onde fica | O que fazer |
|---|---|---|
| **ENA** | Borda dos pinos de controle, extremo esquerdo | **Retirar** e ligar o fio do P2.1 |
| **ENB** | Borda dos pinos de controle, extremo direito | **Retirar** e ligar o fio do P2.4 |
| **5V-EN** | Perto do bloco de alimentação | **Manter** (ativa o regulador de 5 V) |

Com os jumpers de ENA e ENB colocados, o enable fica preso em 5 V: o PWM não tem efeito e os motores andam sempre a 100%.

### 6.5 Alimentação

| Parte | Alimentação sugerida | Observação |
|---|---|---|
| Kit do joystick | USB ou bateria pequena | Alimenta também o joystick e o HC-05 |
| Kit do chassi (LaunchPad) | USB, power bank ou fonte de 5 V | **Não** ligue direto na bateria dos motores |
| Motores | Bateria própria na L298N | Só o GND se junta ao do LaunchPad |

### 6.6 Cuidados

- **Tire os jumpers TXD/RXD do LaunchPad** nas duas placas enquanto o HC-05 estiver em P1.1 e P1.2. Se ficarem, o chip USB da placa disputa esses pinos com o Bluetooth. A gravação do programa continua funcionando sem eles.
- **GND comum** entre MSP, L298N, HC-05 e bateria. Sem isso, nada funciona direito.
- **Tensão da bateria:** a L298N perde cerca de 1,5 a 2 V internamente, e o regulador de 5 V (jumper 5V-EN) precisa de uns 7 V na entrada. Pilhas Ni-MH têm 1,2 V cada: 4 pilhas dão 4,8 V (pouco), 8 pilhas dão 9,6 V. Com bateria fraca o carro pode não andar mesmo com tudo certo.
- **Nunca ligue o pino +5V da L298N e o USB do LaunchPad ao mesmo tempo** se o jumper 5V-EN estiver colocado: seriam duas fontes de 5 V em conflito.
- **Fios dos motores:** se um lado girar ao contrário, troque os dois fios do motor desse lado (ou IN1 por IN2, IN3 por IN4).
- **Rodas no ar** nos primeiros testes, para o carro não sair andando.
- **Joystick solto ao ligar a placa**, por causa da calibração do centro.
- **Verifique os parafusos dos bornes** da L298N: fio solto ou mal preso é comum e foi a causa do problema que tivemos na montagem.

---

## 7. Testes e troubleshooting

Isole o problema por camadas, de trás para frente.

### 7.1 Ordem sugerida de testes

1. **Chassi sozinho (sem joystick e sem Bluetooth).** No `main` do chassi, antes do `while(1)`, force `rx_on = 1; rx_y = 200; rx_x = 128;` e, dentro do `while(1)`, `timeout = 0;`. As quatro rodas devem arrancar suavemente para frente. **Remova essas linhas depois do teste**: se `timeout = 0` ficar no código, o failsafe fica desativado.
2. **Fio direto.** Ligue o P1.2 do joystick no P1.1 do chassi (mais o GND comum), sem os HC-05. Funcionando, o código dos dois lados está certo.
3. **Com Bluetooth.** Só depois de a etapa 2 funcionar, coloque os módulos pareados no meio. Se falhar aqui, o problema está nos módulos (pareamento ou baud rate).
4. **Failsafe.** Desligue o joystick: o chassi deve parar em cerca de 300 ms.

### 7.2 Diagnóstico pelo LED (opcional, só no chassi)

Para ver se os pacotes estão chegando, o LED vermelho do chassi (P1.0) pode ser usado como indicador. Não faz parte dos requisitos: é uma ferramenta de depuração.

| LED | Significado |
|---|---|
| Apagado | Nenhum byte chega ao P1.1 (fiação, pareamento, joystick desligado) |
| Pisca rápido | Bytes chegam, mas nenhum pacote passa no checksum (baud rate diferente, ruído) |
| Pisca lento | Pacotes válidos chegam, mas `rx_on = 0` (botão do joystick não foi apertado) |
| Aceso fixo | Comunicação OK e sistema ligado |

### 7.3 Sintomas e causas prováveis

| Sintoma | Causa provável |
|---|---|
| Carro não anda, joystick liga | O botão não foi apertado (o sistema começa desligado), fiação TX/RX, GND comum, bateria fraca |
| Anda a toda velocidade, sem controle | Jumpers de ENA/ENB ainda colocados |
| Anda e depois para sozinho | Queda de tensão reiniciando o LaunchPad, ou perda de pacotes (failsafe) |
| Anda só para um lado | Fio de motor ou de IN invertido, ou um eixo do joystick sem sinal |
| Frente e ré trocadas | Inverter os fios dos dois motores, ou IN1↔IN2 e IN3↔IN4 |
| Curva para o lado errado | Trocar `acel + dir` e `acel - dir` entre si no chassi |
| Responde com atraso | É a média móvel (~160 ms); para mais resposta, reduza o 8 |
| Carro "anda sozinho" parado | Joystick ligado inclinado (calibração errada): aperte RESET com ele solto |
| Terminal serial mostra lixo | Baud rate diferente de 9600 |

---

## 8. Pontos de atenção

Itens que valem ser conhecidos pela equipe e que não impedem o funcionamento:

1. **Clock do ADC10 abaixo da faixa recomendada.** O ADC10CLK está em 250 kHz (SMCLK / 4), e o datasheet recomenda de 450 kHz a 6,3 MHz (o slide do professor também mostra essa faixa). Funciona na prática, mas o mais seguro é usar só `ADC10DIV0` (divide por 2, ADC10CLK = 500 kHz). O tempo de amostragem continua folgado: 8 ciclos a 500 kHz = 16 µs, contra o mínimo de ~2,47 µs.
2. **Conversões extras.** O ADC converte A3, A2, A1 e A0 sem necessidade, por causa do modo sequência (que desce até A0). Não prejudica, só gasta conversões.
3. **`BCSCTL3 = LFXT1S1` no joystick** não tem efeito prático, porque o ACLK não é usado.
4. **PWM audível.** Com `TA1CCR0 = 255` e SMCLK de 1 MHz, o PWM é de ~3,9 kHz. Se os motores "chiarem", veja a alternativa na seção 3.5.
5. **Calibração só no início.** O centro do joystick é medido uma vez, ao ligar. Se for ligado inclinado, é preciso apertar RESET com ele solto.
6. **Checksum simples (XOR).** Detecta a maioria dos erros do Bluetooth, mas não todos (ver seção 5.3). É suficiente para este projeto.
7. **Código não cobre pareamento.** A configuração master/slave dos HC-05 é feita por comandos AT na bancada, fora do código do MSP430.
