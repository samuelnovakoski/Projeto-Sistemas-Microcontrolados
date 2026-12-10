# Controle de Chassi 4WD com Joystick

## Sobre o projeto

Projeto desenvolvido para a disciplina de Microcontroladores, com o objetivo de implementar o controle remoto de um veículo 4WD (quatro rodas) utilizando um joystick microcontrolado.

O sistema utiliza dois kits de microcontroladores MSP430, comunicação Bluetooth via UART e controle dos motores por sinais PWM, permitindo controlar a aceleração e a direção do veículo por meio do joystick.

## Repositório

Este repositório armazena os códigos-fonte, a documentação e os demais arquivos relacionados ao desenvolvimento do projeto.

```
/chassi/main.c      código gravado no kit do chassi (receptor)
/joystick/main.c    código gravado no kit do joystick (transmissor)
README.md           documentação técnica do projeto
```

## Equipe

*Em desenvolvimento.*

---

## Sumário

1. [Introdução e escopo](#1-introdução-e-escopo)
2. [Arquitetura do sistema](#2-arquitetura-do-sistema)
3. [Rastreabilidade dos requisitos](#3-rastreabilidade-dos-requisitos)
4. [Implementação do chassi](#4-implementação-do-chassi)
5. [Implementação do joystick](#5-implementação-do-joystick)
6. [Protocolo de comunicação](#6-protocolo-de-comunicação)
7. [Configuração dos módulos Bluetooth](#7-configuração-dos-módulos-bluetooth)
8. [Interligação física](#8-interligação-física)
9. [Verificação e validação](#9-verificação-e-validação)
10. [Limitações e possíveis melhorias](#10-limitações-e-possíveis-melhorias)
11. [Referências](#11-referências)

---

## 1. Introdução e escopo

O objetivo do projeto é controlar um veículo de quatro rodas por meio de um joystick, sem fio. O sistema é dividido em dois subsistemas independentes, cada um implementado em um microcontrolador MSP430G2553 (plataforma LaunchPad):

- **Joystick (transmissor):** digitaliza os dois eixos analógicos com o conversor A/D (ADC10), lê o botão liga/desliga, monta um pacote de dados e o transmite por UART a um módulo Bluetooth.
- **Chassi (receptor):** recebe o pacote por outro módulo Bluetooth, valida-o, suaviza os comandos de aceleração e de direção por média móvel e gera os sinais PWM que acionam os motores por meio de pontes H.

Os dois subsistemas **não compartilham memória, variáveis nem funções**. O único elo entre eles é o enlace serial sem fio, por onde trafegam bytes segundo um protocolo definido na [seção 6](#6-protocolo-de-comunicação).

**Premissas comuns aos dois kits:**

| Parâmetro | Valor |
|---|---|
| Microcontrolador | MSP430G2553 |
| Clock | DCO calibrado em 1 MHz (MCLK = SMCLK = 1 MHz) |
| UART | 9600 baud, 8 bits de dados, sem paridade, 1 stop bit (8N1) |
| Módulo Bluetooth | HC-05 (um por kit) |

---

## 2. Arquitetura do sistema

```
        KIT DO JOYSTICK                                       KIT DO CHASSI
┌─────────────────────────────┐                     ┌─────────────────────────────┐
│ Joystick (X, Y) -> ADC10    │                     │ UART RX (interrupção)       │
│ Botão liga/desliga          │                     │   -> máquina de estados     │
│ Montagem do pacote (5 bytes)│                     │ Média móvel (aceleração e   │
│ UART TX                     │                     │   direção)                  │
└──────────────┬──────────────┘                     │ Mistura diferencial         │
               │ P1.2 (TXD)                         │ PWM (Timer1_A) -> L298N     │
         [HC-05 master] ~~~~~~ Bluetooth ~~~~~~ [HC-05 slave]                    │
                                                    └──────────────▲──────────────┘
                                                                   │ P1.1 (RXD)
```

**Fluxo de dados:**

1. O joystick amostra os eixos X e Y e o botão, e transmite, aproximadamente a cada 20 ms, um pacote de 5 bytes.
2. O par de módulos Bluetooth atua como um enlace serial transparente: os bytes entregues ao módulo transmissor são reproduzidos, sem alteração, na saída do módulo receptor.
3. O chassi reconstrói o pacote byte a byte por meio de uma máquina de estados e valida a integridade por checksum.
4. A cada 20 ms, o chassi aplica zona morta e média móvel aos comandos, combina aceleração e direção em velocidades individuais por lado e atualiza os ciclos de trabalho dos PWMs.
5. Na ausência de pacotes válidos por um intervalo da ordem de 300 ms, o chassi interrompe os motores (*failsafe*).

---

## 3. Rastreabilidade dos requisitos

Esta seção associa cada requisito da atividade ao trecho de código que o atende, com o objetivo de demonstrar que não há funcionalidades sem justificativa no escopo do projeto.

### 3.1 Requisitos × implementação

| Requisito | Pontuação | Implementação |
|---|---|---|
| Leitura dos sinais analógicos do joystick com o ADC10 | 1,5 | Joystick: `ini_adc10`, `ini_t0`, `RTI_ADC10` |
| Protocolo de envio de dados ao chassi por UART–Bluetooth | 1,0 | Joystick: `envia_pacote`, `envia_char`. Chassi: `RTI_UART_RX` |
| Push-button para ligar/desligar joystick e veículo | 0,5 | Joystick: `ler_botao` (campo `st` do pacote). Chassi: `rx_on` |
| Geração de PWM para os motores (pontes H) | 1,0 | Chassi: `ini_t1PWM`, `motor_esq`, `motor_dir` |
| Leitura dos comandos recebidos pela UART/Bluetooth | parte de 2,0 | Chassi: `ini_UART`, `RTI_UART_RX` |
| Aceleração suave (média móvel), proporcional ao deslocamento | 1,0 | Chassi: `main` (`buf_acel`, `soma_acel`) |
| Direção suave (média móvel), proporcional ao deslocamento | 1,0 | Chassi: `main` (`buf_dir`, `soma_dir`) |
| Configuração das UARTs dos dois kits com um par de módulos Bluetooth | 1,5 | `ini_UART` nos dois kits e configuração AT dos HC-05 |
| Integração e funcionamento do sistema | 2,5 | Protocolo comum, baud rate comum, interligação da seção 8 |

### 3.2 Classificação dos elementos de código

Alguns elementos não constam literalmente no enunciado, mas são necessários para que um requisito seja cumprido de forma confiável ou para garantir segurança operacional. A tabela a seguir os classifica.

| Elemento | Classe | Justificativa |
|---|---|---|
| `ini_ucon` | Suporte | Define o clock dos timers, do ADC e da UART |
| `ini_t0` (chassi) | Suporte ao requisito de média móvel | A média móvel exige atualização em intervalo fixo |
| `ini_t1PWM`, `motor_esq`, `motor_dir` | Requisito direto | PWM e sentido de rotação para as pontes H |
| `ini_UART`, `RTI_UART_RX` | Requisito direto | Recepção e interpretação dos comandos |
| Média móvel (aceleração e direção) | Requisito direto | Exigida explicitamente no enunciado |
| Mistura diferencial (`acel ± dir`) | Necessário | Converte duas grandezas de comando em duas velocidades de motor |
| Zona morta | Suporte | Evita movimento espúrio causado pela instabilidade do ponto central do potenciômetro |
| Cabeçalho `0xAA` e checksum | Suporte ao requisito de protocolo | Sincronização e detecção de corrupção |
| *Failsafe* (timeout) | Segurança | Impede que o veículo permaneça em movimento após perda do enlace |
| LPM0 | Otimização opcional | Reduz o consumo sem alterar a funcionalidade |
| Calibração do centro | Suporte ao requisito de ADC | Compensa a dispersão do ponto central de cada potenciômetro |
| `ler_botao` com debounce | Requisito direto | Filtra o ruído de contato do botão mecânico |

---

## 4. Implementação do chassi

O kit do chassi executa quatro tarefas: receber e validar pacotes, manter uma base de tempo fixa de 20 ms, suavizar os comandos por média móvel e acionar os motores. Utiliza o Timer0_A (base de tempo), o Timer1_A (PWM) e a USCI_A0 (UART).

### 4.1 Variáveis globais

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

| Variável | Descrição | Escrita em | Leitura em |
|---|---|---|---|
| `rx_x` | Direção recebida (0 a 255, centro em 128) | `RTI_UART_RX` | `main` |
| `rx_y` | Aceleração recebida (0 a 255, centro em 128) | `RTI_UART_RX` | `main` |
| `rx_on` | Estado liga/desliga (1 = ligado) | `RTI_UART_RX` | `main` |
| `timeout` | Ticks de 20 ms desde o último pacote válido | `RTI_T0` (incrementa) e `RTI_UART_RX` (zera) | `main` |
| `tick_20ms` | Sinalização de que decorreram 20 ms | `RTI_T0` | `main` |
| `buf_acel`, `buf_dir` | Últimas 8 amostras de cada comando (vetor circular) | `main` | `main` |
| `soma_acel`, `soma_dir` | Soma corrente das 8 amostras | `main` | `main` |
| `idx` | Posição atual nos vetores circulares | `main` | `main` |

As variáveis escritas em rotinas de interrupção e lidas no laço principal são declaradas `volatile`, para impedir que o compilador mantenha seus valores em registradores e deixe de observar as alterações. As estruturas da média móvel são manipuladas apenas no `main` e dispensam o qualificador.

A janela da média móvel foi fixada em 8 amostras. Com a atualização a cada 20 ms, resulta em uma rampa de 160 ms, suficiente para suavizar o comando sem comprometer a resposta do veículo. Além disso, a divisão por 8 é uma operação de baixo custo computacional.

### 4.2 Sistema de clock — `ini_ucon`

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

| Instrução | Efeito |
|---|---|
| `WDTCTL = WDTPW + WDTHOLD` | Interrompe o watchdog, evitando reinicializações |
| `DCOCTL` e `BCSCTL1` com as constantes `CALDCO_1MHZ` e `CALBC1_1MHZ` | Carrega a calibração de fábrica do DCO em 1 MHz |
| `BCSCTL2 = 0` | SMCLK sem divisor: SMCLK = 1 MHz |
| `BCSCTL3 = 0` | Sem cristal externo |
| `__enable_interrupt()` | Habilita interrupções mascaráveis |

**Critério de escolha do clock.** A corrente de operação de um microcontrolador CMOS cresce aproximadamente de forma proporcional à frequência de clock. O processamento por ciclo de 20 ms é reduzido (duas médias móveis, a mistura diferencial e duas atribuições de registradores de comparação), de modo que a carga computacional é pequena frente ao intervalo disponível. Adotou-se, portanto, o menor clock calibrado que atende com folga o periférico mais exigente: UART a 9600 baud (divisor 104, com erro reduzido), PWM com 256 níveis e base de tempo de 20 ms.

### 4.3 Configuração dos pinos — `ini_p1_p2`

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

Cada lado do veículo (dois motores em paralelo) ocupa um canal da ponte H, que requer um sinal de PWM (velocidade) e dois sinais de direção.

| Função | Pino | Configuração |
|---|---|---|
| PWM esquerdo (TA1.1) | P2.1 | Saída com função alternativa (`P2SEL`) |
| PWM direito (TA1.2) | P2.4 | Saída com função alternativa (`P2SEL`) |
| Direção esquerda (IN1/IN2) | P1.4 / P1.5 | Saídas digitais, inicializadas em nível baixo |
| Direção direita (IN3/IN4) | P1.6 / P1.7 | Saídas digitais, inicializadas em nível baixo |
| UART (RXD/TXD) | P1.1 / P1.2 | Função alternativa (`P1SEL` e `P1SEL2`) |

### 4.4 Base de tempo — `ini_t0`

```c
void ini_t0(void){
  TA0CTL = TASSEL1 + ID0 + ID1 + MC0 + TACLR;
  TA0CCR0 = 2499;
  TA0CCTL0 = CCIE;
}
```

**Finalidade.** A média móvel só possui resposta temporal previsível se for atualizada em intervalos constantes. Caso fosse executada a cada pacote recebido, o comportamento dependeria da taxa de envio do outro kit. O Timer0 fornece, então, uma interrupção periódica de 20 ms (50 Hz).

**Dimensionamento:**

```
f_timer = SMCLK / divisor = 1 MHz / 8 = 125 kHz
contagens = 125 kHz × 20 ms = 2500
TA0CCR0 = contagens − 1 = 2499
```

O modo *up* (`MC0`) faz o contador variar de 0 a `TA0CCR0`, de modo que o período corresponde a `TA0CCR0 + 1` contagens. `CCIE` habilita a interrupção de comparação do módulo 0.

### 4.5 Geração de PWM — `ini_t1PWM`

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

**Finalidade.** O Timer1_A gera dois sinais PWM independentes (canais CCR1 e CCR2, disponíveis em P2.1 e P2.4). A independência dos canais permite produzir curvas por diferença de velocidade entre os lados.

**Dimensionamento:**

```
f_PWM = 1 MHz / (TA1CCR0 + 1) = 1 MHz / 256 ≈ 3,9 kHz
resolução = 256 níveis
```

Como o período é de 256 contagens e a velocidade varia de 0 a 255, o ciclo de trabalho é numericamente igual à velocidade, dispensando conversões: `TA1CCR1 = velocidade`. O modo de saída 7 (*reset/set*, `OUTMOD0 + OUTMOD1 + OUTMOD2`) mantém a saída em nível alto de 0 até `CCRx` e em nível baixo de `CCRx` até `CCR0`.

**Observação.** A frequência de 3,9 kHz situa-se na faixa audível e pode produzir ruído nos motores. Uma alternativa é adotar `TA1CCR0 = 127` (≈ 7,8 kHz, 128 níveis), com deslocamento de um bit à direita no valor atribuído aos registradores `TA1CCR1` e `TA1CCR2`.

### 4.6 Configuração da UART — `ini_UART`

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

| Instrução | Efeito |
|---|---|
| `UCSSEL1` | Fonte de clock da UART: SMCLK (1 MHz) |
| `UCSWRST` | Mantém a USCI em reset durante a configuração; é limpo ao final |
| `UCA0BR0 = 104`, `UCA0BR1 = 0` | Divisor de baud rate: 1 000 000 / 9600 ≈ 104,17 |
| `UCA0MCTL = UCBRS0` | Modulação de segundo estágio = 1, que compensa a parte fracionária (0,17) do divisor |
| `UCA0CTL0` inalterado | Formato 8N1 (8 bits, sem paridade, 1 stop bit) |
| `IE2 = UCA0RXIE` | Interrupção a cada byte recebido |

Os valores `UCBRx = 104`, `UCBRSx = 1` e `UCBRFx = 0` correspondem à entrada de 1 MHz / 9600 baud da tabela de baud rates do *MSP430x2xx Family User's Guide* (SLAU144). Apenas a interrupção de recepção é habilitada, pois o chassi não transmite.

### 4.7 Recepção do protocolo — `RTI_UART_RX`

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

A rotina implementa uma **máquina de estados finitos** que reconstrói o pacote a partir dos bytes recebidos individualmente.

| Estado | Condição de entrada | Ação | Próximo estado |
|---|---|---|---|
| 0 | Qualquer byte | Se `b == 0xAA`, reconhece o cabeçalho; caso contrário, descarta | 1 (se cabeçalho) |
| 1 | Byte seguinte | Armazena X | 2 |
| 2 | Byte seguinte | Armazena Y | 3 |
| 3 | Byte seguinte | Armazena status | 4 |
| 4 | Byte seguinte | Compara `b` com `x ^ y ^ st`; se igual, publica os valores e zera `timeout` | 0 |

Características relevantes:

- As variáveis `estado`, `x`, `y` e `st` são `static`, preservando seu valor entre ativações da interrupção.
- Os valores acessados pelo laço principal (`rx_x`, `rx_y`, `rx_on`) são atualizados **somente quando o pacote é íntegro**. Pacotes corrompidos não chegam aos atuadores.
- O contador `timeout` é zerado apenas por pacotes válidos, constituindo um indicador de que o enlace está ativo.
- A leitura de `UCA0RXBUF` limpa automaticamente a flag de recepção.
- A rotina não desperta a CPU: o laço principal consome os dados no próximo tick de 20 ms.
- A comparação do cabeçalho utiliza `==`. O emprego de `=` (atribuição) compilaria sem erro, mas tornaria a condição sempre verdadeira e inviabilizaria a sincronização.

### 4.8 Base de tempo — `RTI_T0`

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

A rotina apenas sinaliza o decurso do intervalo (`tick_20ms`), mantendo curto o tempo em interrupção, e incrementa `timeout` com saturação em 255 para evitar estouro. A macro `__bic_SR_register_on_exit(LPM0_bits)` limpa os bits de baixo consumo do registrador de status salvo na pilha, de modo que a CPU retorna ativa ao fim da interrupção.

### 4.9 Acionamento dos motores — `motor_esq` e `motor_dir`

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

O argumento `vel` pertence ao intervalo [−255, 255]. O **sinal** determina o sentido de rotação, por meio dos pinos de direção da ponte H; o **módulo** é atribuído ao registrador de comparação e define o ciclo de trabalho.

| IN1/IN2 (ou IN3/IN4) | Sentido |
|---|---|
| 1 / 0 | Frente |
| 0 / 1 | Ré |

### 4.10 Laço principal — `main`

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

O laço principal é organizado em etapas executadas a cada tick de 20 ms:

1. **Suspensão em LPM0.** `__bis_SR_register(LPM0_bits + GIE)` interrompe a CPU, mantendo o SMCLK ativo para timers e UART. A interrupção do Timer0 reativa a CPU. O bit `GIE` é incluído para garantir interrupções habilitadas durante a suspensão.
2. **Verificação do tick.** A flag `tick_20ms` assegura que o processamento ocorra somente na base de tempo fixa, ainda que a CPU seja reativada por outro evento.
3. **Parada de segurança.** Se `rx_on == 0` ou `timeout > 15` (da ordem de 300 ms sem pacote válido), os buffers são zerados e os motores parados. A limpeza dos buffers garante que, ao religar, a aceleração parta de zero, e não de um valor residual.
4. **Centralização.** O valor recebido (0 a 255, centro em 128) é convertido em grandeza com sinal por `(valor − 128) × 2`, resultando em, aproximadamente, −256 a +254, posteriormente limitado a ±255.
5. **Zona morta.** Valores com módulo inferior a 10 são anulados. Como a escala foi multiplicada por 2, equivale a ±5 no valor bruto de 0 a 255. A medida evita movimento espúrio quando o potenciômetro não repousa exatamente no centro.
6. **Média móvel de 8 amostras**, uma para a aceleração e outra para a direção. A soma é atualizada de forma incremental: subtrai-se a amostra mais antiga, adiciona-se a nova e divide-se por 8. A implementação evita somar todo o vetor a cada ciclo.
7. **Mistura diferencial.**

```
esquerda = aceleração + direção
direita  = aceleração − direção
```

Com o joystick apenas à frente (`dir = 0`), os dois lados recebem a mesma velocidade. Com deslocamento lateral, um lado é acelerado e o outro desacelerado, produzindo a curva. O resultado é limitado a ±255 antes de ser enviado às funções de acionamento.

**Exemplo numérico.** Para `rx_y = 200` e `rx_x = 128`: `acel = (200 − 128) × 2 = 144` e `dir = 0`. A cada tick, entra no filtro uma amostra de valor 144 e a média cresce 18 unidades (144/8), alcançando 144 após 8 ticks (160 ms). Os dois lados recebem `TA1CCR = 144`, o que corresponde a um ciclo de trabalho de cerca de 56%.

> O sentido da curva depende da orientação física do joystick. Caso o veículo curve para o lado oposto ao comandado, basta permutar as expressões de `esq` e `dire`.

---

## 5. Implementação do joystick

O kit do joystick digitaliza os dois eixos, lê o botão, monta o pacote e o transmite. Utiliza o Timer0_A (gatilho do conversor), o ADC10 com DTC e a USCI_A0 (UART).

### 5.1 Variáveis globais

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

| Variável | Descrição | Escrita em | Leitura em |
|---|---|---|---|
| `ADC_data_vector[48]` | Destino do DTC: 48 conversões por bloco (8 varreduras de 6 canais) | DTC (hardware) | `RTI_ADC10` |
| `media_x`, `media_y` | Média de 8 amostras de cada eixo (0 a 1023) | `RTI_ADC10` | `main` |
| `novo` | Indica a disponibilidade de um novo bloco de dados | `RTI_ADC10` | `main` |
| `ligado` | Estado liga/desliga, alternado pelo botão; inicia em 0 | `ler_botao` | `main`, `ler_botao` |
| `bot_estavel`, `bot_cont` | Estado filtrado do botão e contador do debounce | `ler_botao` | `ler_botao` |
| `calibrado`, `cx`, `cy` | Controle e valores da calibração do ponto central | `main` | `main` |

Declaram-se `volatile` as variáveis modificadas fora do fluxo do laço principal (pelo DTC ou pela rotina de interrupção). O sistema inicia **desligado** (`ligado = 0`), de modo que o veículo só se movimenta após o primeiro acionamento do botão.

### 5.2 Clock — `ini_ucon`

Configuração idêntica à do chassi (DCO em 1 MHz, SMCLK = 1 MHz), o que torna idênticos os registradores da UART nos dois kits. O requisito de compatibilidade é a **taxa de transmissão**, e não o clock. A instrução `BCSCTL3 = LFXT1S1` seleciona o VLO como fonte do ACLK; como o ACLK não é utilizado, não há efeito funcional.

### 5.3 Configuração dos pinos — `ini_p1_p2`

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
| P1.4 (A4) | Eixo X (direção) | Entrada analógica (`ADC10AE0`) |
| P1.5 (A5) | Eixo Y (aceleração) | Entrada analógica (`ADC10AE0`) |
| P2.0 | Botão | Entrada com resistor de *pull-up* interno |
| P1.0 | LED indicador | Saída; aceso quando `ligado = 1` |
| P1.1 / P1.2 | UART (RXD/TXD) | Função alternativa (`P1SEL` e `P1SEL2`) |

O *pull-up* interno é obtido com `P2REN = BIT0` (habilita o resistor) e `P2OUT = BIT0` (seleciona *pull-up*). O pino permanece em nível alto com o botão solto e vai a nível baixo ao ser pressionado, dispensando resistor externo.

### 5.4 Gatilho do conversor — `ini_t0`

```c
void ini_t0(void){
  TA0CTL = TASSEL1 + MC0 + TACLR;
  TA0CCTL1 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA0CCR0 = 416;
  TA0CCR1 = 208;
}
```

O Timer0 gera internamente um sinal PWM (TA0.1) cuja borda de subida dispara cada conversão do ADC10 por hardware, sem intervenção da CPU. O sinal não é roteado a nenhum pino.

**Dimensionamento.** O período foi definido de modo que um bloco de 48 conversões do DTC dure aproximadamente 20 ms, produzindo cerca de 50 pacotes por segundo:

```
período do gatilho = 20 ms / 48 ≈ 416,7 µs
contagens (1 MHz) ≈ 417
TA0CCR0 = 417 − 1 = 416    (f_gatilho ≈ 2,4 kHz)
TA0CCR1 = 208              (ciclo de trabalho ≈ 50%; apenas a borda de subida é relevante)
```

**Restrição inferior.** O período do gatilho deve exceder a duração de uma conversão completa: 8 ciclos de amostragem + 13 de conversão = 21 ciclos de ADC10CLK = 84 µs (com ADC10CLK = 250 kHz). O período adotado de 417 µs atende a esse limite com margem superior a 4×.

### 5.5 Conversor A/D e DTC — `ini_adc10`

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

**Registrador `ADC10CTL0`**

| Campo | Efeito |
|---|---|
| `ADC10SHT0` | Tempo de amostragem de 8 ciclos de ADC10CLK |
| `ADC10ON` | Liga o núcleo do conversor |
| `ADC10IE` | Interrupção ao final de cada bloco do DTC |
| `SREF = 0` (padrão) | VR+ = VCC e VR− = GND |
| `MSC = 0` (padrão) | Uma conversão por borda do gatilho |

**Registrador `ADC10CTL1`**

| Campo | Efeito |
|---|---|
| `INCH0 + INCH2` | Canal mais alto da sequência: A5 |
| `SHS0` | Gatilho: saída TA0.1 do Timer0 |
| `ADC10SSEL0 + ADC10SSEL1` | Fonte de clock: SMCLK |
| `ADC10DIV0 + ADC10DIV1` | Divisão por 4: ADC10CLK = 250 kHz |
| `CONSEQ0 + CONSEQ1` | Sequência de canais repetida |

No modo de sequência, o ADC10 converte desde o canal indicado em `INCH` até A0, em ordem decrescente. Com A5 como canal mais alto, cada varredura compreende seis conversões (A5, A4, A3, A2, A1, A0), das quais apenas A5 (eixo Y) e A4 (eixo X) são aproveitadas.

**Tempo de amostragem.** O critério adotado é

```
t_sample > (Rs + Ri) · ln(2¹¹) · Ci
```

com Ri = 2 kΩ (resistência do multiplexador), Ci = 27 pF e ln(2¹¹) ≈ 7,625. Para um potenciômetro de 10 kΩ (valor típico, a confirmar para o componente utilizado):

```
t_sample > (10 kΩ + 2 kΩ) × 7,625 × 27 pF ≈ 2,47 µs
```

Com ADC10CLK = 250 kHz (período de 4 µs), o mínimo seria atendido com 4 ciclos (16 µs). Foram adotados 8 ciclos (32 µs), configuração que mantém folga de projeto sem prejudicar a taxa, uma vez que o intervalo entre disparos é de 417 µs.

**DTC (*Data Transfer Controller*).** O DTC transfere cada resultado de conversão diretamente para a RAM, sem intervenção da CPU, e gera uma única interrupção por bloco.

| Registrador | Valor | Efeito |
|---|---|---|
| `ADC10DTC0 = ADC10CT` | Transferência contínua | Ao completar um bloco, reinicia do início do vetor |
| `ADC10DTC1 = 48` | 48 transferências | 8 varreduras × 6 canais |
| `ADC10SA` | Endereço de `ADC_data_vector` | Destino da primeira transferência |

**Taxa resultante.** Um bloco de 48 conversões a ≈ 2,4 kHz dura cerca de 20 ms, definindo a taxa de envio de pacotes (~50 por segundo).

`ADC10AE0 = BIT4 + BIT5` habilita a função analógica dos pinos P1.4 e P1.5. A habilitação de conversões (`ENC`) é a última instrução, pois a maior parte dos campos de configuração só pode ser alterada com `ENC = 0`.

### 5.6 Cálculo das médias — `RTI_ADC10`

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

O vetor armazena os resultados na ordem de conversão, ou seja, A5, A4, A3, A2, A1, A0, repetidos oito vezes:

```
índice:  0   1   2   3   4   5 | 6   7   8 ...
canal:   A5  A4  A3  A2  A1  A0| A5  A4  A3 ...
         Y   X   (descartados)   Y   X
```

Os índices `k` (0, 6, ..., 42) correspondem ao eixo Y e `k + 1` ao eixo X. A divisão por 8 (`>> 3`) produz a média de 8 amostras por eixo, o que atenua o ruído. A soma máxima (8 × 1023 = 8184) cabe em 16 bits. Ao final, a rotina sinaliza o laço principal e reativa a CPU.

### 5.7 Funções auxiliares

**Normalização — `ajusta`**

```c
unsigned char ajusta(unsigned int media, int centro){
  int r = (int)(media >> 2) - centro + 128;
  if(r < 0) r = 0;
  if(r > 255) r = 255;
  return (unsigned char)r;
}
```

A função (i) reduz a resolução de 10 para 8 bits (`>> 2`), (ii) desloca a escala para que a posição de repouso corresponda a 128, e (iii) satura o resultado em [0, 255]. A variável intermediária é do tipo `int` (com sinal) para que resultados negativos possam ser detectados e saturados, em vez de sofrerem *wrap-around*.

**Calibração do ponto central** (executada no `main` na primeira leitura):

```c
if(!calibrado){
  cx = media_x >> 2;
  cy = media_y >> 2;
  calibrado = 1;
}
```

O ponto central de cada potenciômetro difere do valor nominal (512). A medição única na inicialização assume que o joystick esteja em repouso e adota o valor lido como centro. **Se o dispositivo for energizado com o joystick deslocado, o centro será adotado incorretamente**; a correção consiste em reiniciar a placa com o joystick em repouso.

**Leitura do botão — `ler_botao`**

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

A função é executada uma vez por bloco do ADC (~20 ms). A transição do estado do botão só é aceita após **três leituras consecutivas** diferentes do estado estável (~60 ms), filtrando o ruído de contato (*debounce*). Apenas a borda de descida (acionamento) alterna o estado `ligado`; a liberação do botão não produz efeito. O LED P1.0 reflete o valor de `ligado`.

### 5.8 Transmissão — `ini_UART`, `envia_char` e `envia_pacote`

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

- `ini_UART` replica a configuração do chassi (9600 baud, 8N1), sem habilitar a interrupção de recepção, pois o joystick apenas transmite.
- `envia_char` aguarda a flag `UCA0TXIFG` (buffer de transmissão livre) antes de escrever em `UCA0TXBUF`. Sem essa espera, um byte poderia sobrescrever o anterior ainda não transferido ao registrador de deslocamento. A escrita no buffer limpa a flag automaticamente.
- `envia_pacote` emite os cinco bytes na ordem esperada pela máquina de estados do chassi.

**Temporização.** Cada byte ocupa 10 bits no enlace (start, 8 dados, stop): 10 / 9600 ≈ 1,04 ms. O pacote de 5 bytes consome ≈ 5,2 ms, valor inferior ao período de 20 ms entre pacotes. A função é bloqueante, o que é aceitável porque o joystick não executa tarefas concorrentes que dependam dessa janela.

### 5.9 Laço principal — `main`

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

O Timer0 é inicializado por último, de modo que o primeiro disparo do conversor ocorra apenas quando o ADC10 e a UART já estejam configurados. O laço principal permanece em LPM0 até que a rotina `RTI_ADC10` sinalize a disponibilidade de um novo bloco; a cada ativação, executa a calibração (apenas na primeira vez), a leitura do botão, a normalização dos eixos e o envio do pacote.

**Sequência temporal de um ciclo (~20 ms):**

| Instante | Elemento | Evento |
|---|---|---|
| 0 a ~20 ms | Timer0, ADC10, DTC | 48 conversões, uma a cada ~417 µs, armazenadas sem uso da CPU |
| ~20 ms | `RTI_ADC10` | Cálculo de `media_x` e `media_y`; `novo = 1`; reativação da CPU |
| em seguida | `main` | Calibração (1ª vez), `ler_botao`, `ajusta`, `envia_pacote` |
| ~5 ms | UART | Transmissão dos 5 bytes, concorrente ao início do bloco seguinte |
| restante | CPU | Suspensa em LPM0 |

---

## 6. Protocolo de comunicação

### 6.1 Formato do pacote

O pacote possui comprimento fixo de 5 bytes.

| Byte | Campo | Descrição |
|---|---|---|
| 0 | Cabeçalho | `0xAA`; marca o início do pacote |
| 1 | X | Direção; 0 a 255, centro em 128 |
| 2 | Y | Aceleração; 0 a 255, centro em 128 |
| 3 | Status | 1 = ligado; 0 = desligado |
| 4 | Checksum | `X ^ Y ^ Status` |

### 6.2 Correspondência entre os subsistemas

| Joystick | Campo | Chassi | Efeito |
|---|---|---|---|
| `ajusta(media_x, cx)` | X | `rx_x` → `dir = (rx_x − 128) × 2` | Direção (curva) |
| `ajusta(media_y, cy)` | Y | `rx_y` → `acel = (rx_y − 128) × 2` | Aceleração (frente/ré) |
| `ligado` | Status | `rx_on` | 0 = motores parados |
| `0xAA` | Cabeçalho | Estado 0 da máquina de estados | Sincronização |
| `x ^ y ^ st` | Checksum | Estado 4 da máquina de estados | Validação de integridade |

### 6.3 Justificativa do cabeçalho

A UART transmite bytes de forma contínua, sem delimitação de mensagens. Se o receptor for ativado no meio de uma transmissão, o fluxo

```
... 80 | FF | 01 | 7E | AA | 80 | FF | 01 | 7E | AA | ...
```

poderia ser interpretado com deslocamento: `80` seria lido como X, `FF` como Y, e assim sucessivamente. O cabeçalho resolve o problema: o estado 0 descarta bytes até encontrar `0xAA`, só então iniciando a montagem do pacote. A mesma lógica ressincroniza o receptor após qualquer byte perdido ou corrompido.

A escolha de `0xAA` é arbitrária, desde que idêntica nos dois kits. Entretanto, o valor `10101010` (bits alternados) é facilmente identificável em osciloscópio, não coincide com `0x00` nem com `0xFF` (padrões frequentes em linha ociosa ou ruído) e é comumente utilizado como byte de sincronização.

**Limitação.** O valor `0xAA` pode ocorrer legitimamente nos dados (por exemplo, X = 170). Isso não afeta a máquina de estados, pois nos estados 1 a 3 o byte é armazenado sem ser comparado ao cabeçalho. O risco restringe-se à perda de um byte no interior do pacote: a máquina se desalinha, o checksum falha, o pacote é descartado e a sincronização é retomada no próximo cabeçalho. Considerando ~50 pacotes por segundo, a perda é de, no máximo, um pacote.

### 6.4 Checksum

O checksum é a operação OU exclusivo (XOR) bit a bit entre os três bytes de dados, calculada pelo transmissor e recalculada pelo receptor. O XOR produz 1 quando os bits são diferentes e 0 quando são iguais.

Exemplo para X = 128, Y = 200 e Status = 1:

```
X       = 0x80 = 1000 0000
Y       = 0xC8 = 1100 1000
X ^ Y   = 0x48 = 0100 1000
Status  = 0x01 = 0000 0001
(X^Y)^S = 0x49 = 0100 1001
```

Sequência transmitida: `0xAA  0x80  0xC8  0x01  0x49`. No estado 4, o chassi calcula `0x80 ^ 0xC8 ^ 0x01 = 0x49`; havendo igualdade com o byte recebido, o pacote é aceito. Em caso de alteração de qualquer byte no trajeto, o checksum recalculado difere do recebido e o pacote é descartado.

**Limitações do XOR.** Dois erros no mesmo bit de bytes distintos se cancelam, e a permutação de dois bytes não é detectada. Para o escopo do projeto, trata-se de proteção suficiente e de baixo custo computacional.

### 6.5 Fluxo completo de um pacote

```
JOYSTICK                                                          CHASSI
ADC10 -> media_x, media_y                                         rx_x, rx_y, rx_on
   |                                                                   ^
ajusta() + ler_botao()                                          RTI_UART_RX
   |                                                            (máquina de estados)
envia_pacote()                                                         ^
   |                                                                   |
UCA0TXBUF -> P1.2 -> [HC-05] ~~~~ ar ~~~~ [HC-05] -> P1.1 -> UCA0RXBUF
```

### 6.6 Parâmetros comuns exigidos

Por não haver memória compartilhada, o funcionamento depende da identidade dos seguintes parâmetros nos dois subsistemas:

| Parâmetro | Valor |
|---|---|
| Taxa de transmissão | 9600 baud, 8N1 (os registradores só diferem se os clocks forem distintos) |
| Estrutura do pacote | Cabeçalho, X, Y, Status, Checksum |
| Cálculo do checksum | `X ^ Y ^ Status` |
| Faixa dos valores | 0 a 255, centro em 128; status 1 = ligado |

A alteração de qualquer um deles em apenas um dos lados resulta em descarte dos pacotes pelo chassi e acionamento do *failsafe*.

### 6.7 *Failsafe*

O contador `timeout` é incrementado a cada 20 ms e zerado apenas por pacotes válidos. Quando excede 15 ticks (da ordem de 300 ms sem comunicação válida), o laço principal do chassi para os motores e limpa os buffers da média móvel. O veículo é, assim, interrompido automaticamente em caso de desligamento do joystick ou perda do enlace.

Distinguem-se duas situações de parada:

| Situação | Observação no chassi | Mecanismo |
|---|---|---|
| Botão em desligado | Pacotes continuam a chegar, com `st = 0` | `rx_on == 0` |
| Joystick desligado ou enlace perdido | Nenhum pacote chega | `timeout > 15` |

---

## 7. Configuração dos módulos Bluetooth

Cada kit utiliza um módulo HC-05. Os módulos são pareados entre si: o do **joystick** opera como **master** e o do **chassi** como **slave**, ambos com a UART configurada em 9600 baud. Durante a operação, o par é transparente para o protocolo.

| Etapa | Comando / Procedimento |
|---|---|
| Entrada no modo AT | Manter pressionado o botão do módulo durante a energização (LED pisca lentamente; UART do modo AT a 38400 baud) |
| Módulo do chassi (slave) | `AT+ROLE=0`; `AT+ADDR?` para obter o endereço |
| Módulo do joystick (master) | `AT+ROLE=1`; `AT+CMODE=0`; `AT+BIND=<endereço do slave, com vírgulas>` |
| Senha (ambos) | `AT+PSWD=<senha>` |
| Taxa de transmissão (ambos) | `AT+UART=9600,0,0` |

A sintaxe dos comandos pode variar conforme o firmware do módulo e deve ser conferida na respectiva folha de dados. Os comandos devem ser terminados com CR+LF. Após o pareamento, o padrão de sinalização do LED do módulo muda (usualmente, duas piscadas a cada ~2 s).

---

## 8. Interligação física

O sistema utiliza duas placas MSP430 e dois módulos HC-05. As conexões ocorrem apenas entre cada MSP430 e o HC-05 do mesmo lado; entre os módulos o enlace é sem fio.

```
LADO JOYSTICK                                              LADO CHASSI
[MSP430 #1] ─ 4 fios ─ [HC-05 #1] ~~~ ar ~~~ [HC-05 #2] ─ 4 fios ─ [MSP430 #2]
```

### 8.1 MSP430 ↔ HC-05 (idêntica nas duas placas)

Uma linha serial conecta o terminal que transmite ao que recebe; por isso, a ligação é **cruzada**.

| LaunchPad | HC-05 |
|---|---|
| P1.2 (TXD) | RXD |
| P1.1 (RXD) | TXD |
| GND | GND |
| 3V3 ou 5V (conforme o módulo) | VCC |

No sistema, apenas o joystick transmite dados. O P1.1 do joystick e o P1.2 do chassi permanecem ligados por simetria. A ligação TX–TX e RX–RX não gera erro, mas o canal permanece sem comunicação.

### 8.2 Kit do joystick

| Pino do MSP430 | Conexão | Função |
|---|---|---|
| P1.4 (A4) | VRx do joystick | Eixo X |
| P1.5 (A5) | VRy do joystick | Eixo Y |
| P2.0 | SW do joystick | Botão (pull-up interno, ativo em nível baixo) |
| P1.0 | LED da placa | Indicação de `ligado` |
| P1.2 / P1.1 | RXD / TXD do HC-05 | UART |
| GND | GND do joystick e do HC-05 | Referência comum |
| VCC do LaunchPad | Alimentação do joystick | 3,3 V |

O módulo do joystick deve ser alimentado com a mesma tensão do microcontrolador, pois o ADC adota VCC como referência. Uma tensão de alimentação superior ao limite do pino de entrada poderia danificá-lo.

### 8.3 Kit do chassi e ponte H L298N

| Pino do LaunchPad | Pino da L298N | Função |
|---|---|---|
| P2.1 (TA1.1) | ENA | PWM dos motores esquerdos |
| P1.4 | IN1 | Esquerda, frente |
| P1.5 | IN2 | Esquerda, ré |
| P1.6 | IN3 | Direita, frente |
| P1.7 | IN4 | Direita, ré |
| P2.4 (TA1.2) | ENB | PWM dos motores direitos |
| P1.1 / P1.2 | TXD / RXD do HC-05 | UART |
| GND | GND | Referência comum |

**Circuito de potência:**

| Borne | Conexão |
|---|---|
| OUT1 e OUT2 | Dois motores esquerdos, em paralelo |
| OUT3 e OUT4 | Dois motores direitos, em paralelo |
| +12V (VS) | Positivo da bateria dos motores |
| GND | Negativo da bateria e GND do LaunchPad |

```
Bateria (+) ──────────► +12V da L298N
Bateria (−) ──┬───────► GND da L298N
              └───────► GND do LaunchPad    (referência comum obrigatória)
```

### 8.4 Jumpers da L298N

| Jumper | Localização | Procedimento |
|---|---|---|
| ENA | Extremo esquerdo da fileira de pinos de controle | Remover; ligar o sinal do P2.1 |
| ENB | Extremo direito da fileira de pinos de controle | Remover; ligar o sinal do P2.4 |
| 5V-EN | Próximo ao bloco de alimentação | Manter (habilita o regulador de 5 V) |

Com os jumpers de ENA e ENB instalados, os habilitadores permanecem em nível alto e o PWM não exerce controle: os motores operam sempre com ciclo de trabalho de 100%.

### 8.5 Alimentação

| Parte | Alimentação | Observação |
|---|---|---|
| Kit do joystick | USB ou bateria de pequeno porte | Alimenta também o joystick e o HC-05 |
| Kit do chassi (LaunchPad) | USB, power bank ou fonte de 5 V | Não conectar diretamente à bateria dos motores |
| Motores | Bateria dedicada, na L298N | Apenas o GND é comum com o LaunchPad |

### 8.6 Considerações de montagem

- **Jumpers TXD/RXD do LaunchPad.** Devem ser removidos nas duas placas enquanto o HC-05 estiver ligado a P1.1 e P1.2. Caso permaneçam, o conversor USB-serial da placa compete com o módulo pelos mesmos pinos. A gravação do programa não é afetada.
- **Referência de terra.** O GND deve ser comum a MSP430, L298N, HC-05 e bateria.
- **Tensão da bateria.** A L298N apresenta queda interna de aproximadamente 1,5 a 2 V, e o regulador de 5 V (jumper 5V-EN) requer tipicamente cerca de 7 V na entrada. Células Ni-MH fornecem 1,2 V cada: quatro células (4,8 V) são insuficientes; oito células (9,6 V) atendem. Baterias descarregadas podem impedir a movimentação mesmo com o sistema correto.
- **Fontes de 5 V.** Com o jumper 5V-EN instalado, não conectar simultaneamente o pino +5V da L298N e a alimentação USB do LaunchPad.
- **Fiação dos motores.** Se um lado girar em sentido contrário, inverter os dois fios dos motores desse lado (ou permutar IN1/IN2 e IN3/IN4).
- **Bornes de parafuso.** Verificar o aperto: conexões soltas são causa frequente de falha de acionamento.
- **Inicialização do joystick.** Energizar a placa com o joystick em repouso, em razão da calibração do centro.
- **Ensaios iniciais.** Realizar com as rodas suspensas.

---

## 9. Verificação e validação

### 9.1 Procedimento de ensaio

Recomenda-se verificar o sistema por camadas, das mais internas para as mais externas:

1. **Chassi isolado.** Forçar `rx_on = 1; rx_y = 200; rx_x = 128;` antes do `while(1)` e `timeout = 0;` dentro do laço, para simular o comando. As quatro rodas devem arrancar de forma suave para frente. Essas linhas devem ser removidas após o ensaio; a permanência de `timeout = 0` desativa o *failsafe*.
2. **Enlace por fio.** Ligar P1.2 do joystick a P1.1 do chassi (com GND comum), sem os módulos Bluetooth. O funcionamento nessa etapa valida o código dos dois lados e o protocolo.
3. **Enlace Bluetooth.** Inserir os módulos pareados. Falhas nesta etapa, uma vez validada a anterior, indicam problema de pareamento ou de taxa de transmissão dos módulos.
4. **Failsafe.** Desligar o joystick e verificar a parada do chassi em aproximadamente 300 ms.

### 9.2 Diagnóstico por LED (ferramenta opcional)

Uma função de depuração opcional no chassi utiliza o LED P1.0 para indicar o estágio de recepção. Não integra os requisitos da atividade.

| Indicação do LED | Interpretação |
|---|---|
| Apagado | Nenhum byte chega ao P1.1 (fiação, pareamento, joystick desligado) |
| Piscando rápido | Chegam bytes, mas nenhum pacote passa no checksum (taxa de transmissão divergente, ruído) |
| Piscando lento | Pacotes válidos com `rx_on = 0` (botão do joystick não acionado) |
| Aceso | Pacotes válidos e sistema ligado |

### 9.3 Sintomas e causas prováveis

| Sintoma | Causa provável |
|---|---|
| Veículo não se move, joystick ativo | Botão não acionado (o sistema inicia desligado); fiação TX/RX; ausência de GND comum; bateria insuficiente |
| Movimento sempre a velocidade máxima | Jumpers de ENA/ENB instalados |
| Veículo para após breve movimento | Queda de tensão reinicializando o LaunchPad, ou perda de pacotes (*failsafe*) |
| Movimento em um único lado | Fio de motor ou de IN invertido; eixo do joystick sem sinal |
| Frente e ré invertidas | Inverter a fiação dos dois motores, ou IN1↔IN2 e IN3↔IN4 |
| Curva em sentido oposto ao esperado | Permutar `acel + dir` e `acel − dir` no chassi |
| Resposta com atraso perceptível | Efeito da média móvel (~160 ms); reduzir a janela para maior rapidez |
| Movimento espontâneo em repouso | Joystick energizado deslocado (calibração incorreta); reiniciar com joystick em repouso |
| Caracteres ilegíveis em terminal serial | Taxa de transmissão diferente de 9600 baud |

---

## 10. Limitações e possíveis melhorias

1. **Clock do ADC10.** O ADC10CLK está em 250 kHz (SMCLK/4), abaixo da faixa de 450 kHz a 6,3 MHz especificada para o conversor. O funcionamento é satisfatório na prática, porém a adoção de `ADC10DIV0` (divisão por 2, 500 kHz) enquadraria o sistema na especificação. O tempo de amostragem continuaria adequado: 8 ciclos a 500 kHz correspondem a 16 µs, contra o mínimo de ~2,47 µs.
2. **Conversões não aproveitadas.** O modo de sequência converte também A3, A2, A1 e A0, que são descartados. O efeito é apenas de uso desnecessário do conversor.
3. **Configuração do ACLK.** A instrução `BCSCTL3 = LFXT1S1` no joystick não tem efeito funcional, pois o ACLK não é utilizado.
4. **Ruído audível do PWM.** A frequência de ~3,9 kHz pode produzir zumbido nos motores; a alternativa está descrita na seção 4.5.
5. **Calibração única.** O ponto central é medido apenas na inicialização.
6. **Detecção de erros.** O XOR não detecta todos os padrões de erro (seção 6.4). Para maior robustez, poderia ser empregada soma com módulo 256 ou CRC, com acréscimo de custo computacional.
7. **Pareamento.** A associação master/slave dos módulos HC-05 é realizada por comandos AT, externamente ao código do MSP430.

---

## 11. Referências

- Texas Instruments. *MSP430x2xx Family User's Guide* (SLAU144) — capítulos sobre ADC10, Timer_A, USCI (modo UART) e sistema de clock básico.
- Texas Instruments. *MSP430G2x53, MSP430G2x13 Mixed Signal Microcontroller Datasheet* (SLAS735).
- Material didático da disciplina de Sistemas Microcontrolados (UTFPR): *ADC10* e *Comunicação Serial SPI, I²C e UART — Interface USCI*.
- Documentação dos módulos HC-05 (comandos AT) e da ponte H L298N, conforme folhas de dados dos fabricantes dos módulos utilizados.
