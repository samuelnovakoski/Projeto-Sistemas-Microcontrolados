Codigo pra placa do Chassi:
#include <msp430.h>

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

void ini_ucon(void);
void ini_p1_p2(void);
void ini_t0(void);
void ini_t1PWM(void);
void ini_UART(void);
void motor_dir(int vel);
void motor_esq(int vel);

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

void ini_p1_p2(void){
  P1DIR |= BIT4 + BIT5 + BIT6 + BIT7;
  P1OUT &= ~(BIT4 + BIT5 + BIT6 + BIT7);

  P2DIR |= BIT1 + BIT4;
  P2SEL |= BIT1 + BIT4;

  P1SEL |= BIT1 + BIT2;
  P1SEL2 |= BIT1 + BIT2;
}

void ini_t0(void){
  TA0CTL = TASSEL1 + ID0 + ID1 + MC0 + TACLR;
  TA0CCR0 = 2499;
  TA0CCTL0 = CCIE;
}

void ini_t1PWM(void){
  TA1CTL = TASSEL1 + MC0 + TACLR;
  TA1CCR0 = 255;
  TA1CCTL1 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA1CCTL2 = OUTMOD0 + OUTMOD1 + OUTMOD2;
  TA1CCR1 = 0;
  TA1CCR2 = 0;
}

void ini_UART(void){
  UCA0CTL1 = UCSSEL1 + UCSWRST;
  UCA0BR0 = 104;
  UCA0BR1 = 0;
  UCA0MCTL = UCBRS0;
  UCA0CTL1 &= ~UCSWRST;
  IE2 = UCA0RXIE;
}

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

#pragma vector=TIMER0_A0_VECTOR
__interrupt void RTI_T0(void){
  tick_20ms = 1;
  if(timeout < 255){
    timeout++;
  }
  __bic_SR_register_on_exit(LPM0_bits);
}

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

void ini_ucon(void){
  WDTCTL = WDTPW + WDTHOLD;
  DCOCTL = CALDCO_1MHZ;
  BCSCTL1 = CALBC1_1MHZ;
  BCSCTL2 = 0;
  BCSCTL3 = 0;
  __enable_interrupt();
}