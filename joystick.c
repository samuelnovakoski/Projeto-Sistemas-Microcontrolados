#include <msp430.h>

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

void ini_ucon(void);
void ini_p1_p2(void);
void ini_t0(void);
void ini_adc10(void);
void ini_UART(void);
void envia_char(unsigned char c);
void envia_pacote(unsigned char x, unsigned char y, unsigned char st);
unsigned char ajusta(unsigned int media, int centro);
void ler_botao(void);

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

void ini_p1_p2(void){
  P1DIR = BIT0 + BIT6 + BIT7;
  P1OUT = 0;

  P2DIR = 0xFF & ~BIT0;
  P2REN = BIT0;
  P2OUT = BIT0;

  P1SEL |= BIT1 + BIT2;
  P1SEL2 |= BIT1 + BIT2;
}

void ini_t0(void){
  TA0CTL = TASSEL1 + MC0 + TACLR;
  TA0CCTL1 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA0CCR0 = 416;
  TA0CCR1 = 208;
}

void ini_adc10(void){
  ADC10CTL0 = ADC10SHT0 + ADC10ON + ADC10IE;
  ADC10CTL1 = INCH0 + INCH2 + SHS0 + ADC10SSEL0 + ADC10SSEL1 + ADC10DIV0 + ADC10DIV1 + CONSEQ0 + CONSEQ1;
  ADC10AE0 = BIT4 + BIT5;

  ADC10DTC0 = ADC10CT;
  ADC10DTC1 = 48;
  ADC10SA = (unsigned int)ADC_data_vector;
  ADC10CTL0 |= ENC;
}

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

unsigned char ajusta(unsigned int media, int centro){
  int r = (int)(media >> 2) - centro + 128;
  if(r < 0) r = 0;
  if(r > 255) r = 255;
  return (unsigned char)r;
}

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

void ini_ucon(void){
  WDTCTL = WDTPW + WDTHOLD;
  DCOCTL = CALDCO_1MHZ;
  BCSCTL1 = CALBC1_1MHZ;
  BCSCTL2 = 0;
  BCSCTL3 = LFXT1S1;
  __enable_interrupt();
}