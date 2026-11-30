/*----------------------------------------------------------------------------
 * Name:    usbmain.c
 * Purpose: USB Audio Class Demo
 * Version: V1.20
 *----------------------------------------------------------------------------
 *      This software is supplied "AS IS" without any warranties, express,
 *      implied or statutory, including but not limited to the implied
 *      warranties of fitness for purpose, satisfactory quality and
 *      noninfringement. Keil extends you a royalty-free right to reproduce
 *      and distribute executable files created using this software for use
 *      on NXP Semiconductors LPC microcontroller devices only. Nothing else
 *      gives you the right to use this software.
 *
 * Copyright (c) 2009 Keil - An ARM Company. All rights reserved.
 *---------------------------------------------------------------------------*/

/*============================================================================
 * usbdmain.c : the heart of the MP3 / USB-audio player
 *
 * THE BIG PICTURE (read this first)
 *   The board pretends to be a USB SPEAKER. The PC streams digital audio to it
 *   over USB. We turn that stream into sound with the chip's DAC (digital to
 *   analog converter) and the on-board speaker. Three things run "at the same
 *   time" (really: interrupts take turns with the main loop):
 *
 *     PC --USB--> [USB interrupt] --> ring buffer DataBuf[] --> [Timer0 interrupt] --> DAC --> speaker
 *                  (usbhw.c / usbuser.c)   (a FIFO queue)        (TIMER0_IRQHandler below)
 *
 *   1. The USB hardware receives a packet of 32 samples from the PC every
 *      millisecond. With DMA, hardware copies four packets (128 samples) at a
 *      time straight into DataBuf[] without the CPU's help. The USB interrupt
 *      (usbuser.c, USB_EndPoint3) just moves the "DataIn" write index forward.
 *   2. Timer0 fires 32,000 times a second (once per audio sample). In its
 *      interrupt it takes ONE sample out of DataBuf[] (at index DataOut),
 *      scales it by the volume and writes it to the DAC. That is the sample
 *      rate: 32 kHz.
 *   3. The main loop (in main.c) only draws the volume bar and the LED meter
 *      and checks for the exit button.
 *
 * WHY A RING (CIRCULAR) BUFFER
 *   USB delivers samples in bursts and the timer consumes them one at a time,
 *   with no guarantee the two speeds match exactly. DataBuf is a queue of
 *   B_S = 1024 samples (32 ms of audio). DataIn = where USB writes next,
 *   DataOut = where the timer reads next. Both wrap back to 0 at 1024
 *   (done with "& (B_S - 1)", which works because 1024 is a power of 2).
 *   The number of samples waiting = (DataIn - DataOut) & (B_S - 1).
 *============================================================================*/

#include "LPC17xx.h"                        /* LPC17xx definitions */
#include "type.h"

#include "usb.h"
#include "usbcfg.h"
#include "usbhw.h"
#include "usbcore.h"
#include "usbaudio.h"
#include "Board_Buttons.h"

extern  void SystemClockUpdate(void);
extern uint32_t SystemFrequency;
uint8_t  Mute;                                 /* Mute State (set by the PC over USB) */
uint32_t Volume;                               /* Volume Level actually applied       */

/* Where the audio data lives.
 * With USB_DMA on, the buffers are placed in the USB RAM bank (DMA_BUF_ADR)
 * because the USB DMA engine can only reach that memory. InfoBuf holds
 * per-packet info, DataBuf holds the samples (16-bit signed numbers). */
#if USB_DMA
uint32_t *InfoBuf = (uint32_t *)(DMA_BUF_ADR);
short *DataBuf = (short *)(DMA_BUF_ADR + 4*P_C);
#else
uint32_t InfoBuf[P_C];
short DataBuf[B_S];                         /* Data Buffer */
#endif

uint16_t  DataOut;                              /* Data Out Index: next sample the timer plays */
uint16_t  DataIn;                               /* Data In Index: where USB writes next        */

uint8_t   DataRun;                              /* Data Stream Run State (1 = playing)         */
uint16_t  PotVal;                               /* Potenciometer Value (0..~256)               */
uint32_t  VUM;                                  /* VU Meter: running sum of |sample|           */
volatile uint32_t VuLevel;                      /* VU level 0..7 for LEDs                      */
uint32_t  Tick;                                 /* Time Tick: counts Timer0 interrupts         */


/*
 * Get Potentiometer Value
 * Reads the volume knob with the ADC (analog to digital converter), channel 2
 * (pin P0.25). It starts one conversion, waits until the DONE bit (bit 31 of
 * the data register GDR) is set, stops the converter, and stores a value of
 * roughly 0..256 in PotVal. Called from the timer interrupt every 1024 ticks.
 */

void get_potval (void) {
  uint32_t val;

  LPC_ADC->CR |= 0x01000000;              /* Start A/D Conversion (START field = 001) */
  do {
    val = LPC_ADC->GDR;                   /* Read A/D Data Register */
  } while ((val & 0x80000000) == 0);      /* Wait for end of A/D Conversion (DONE bit) */
  LPC_ADC->CR &= ~0x01000000;             /* Stop A/D Conversion */
  /* The 12-bit result sits in bits 15:4 of GDR; these two lines pick out the
   * upper bits and scale them down to a small number (about 0..256). */
  PotVal = ((val >> 8) & 0xF8) +          /* Extract Potenciometer Value */
           ((val >> 7) & 0x08);
}


/*
 * Timer Counter 0 Interrupt Service Routine
 *   executed each 31.25us (32kHz frequency)
 *
 * This is THE audio player. Every call plays exactly one sample.
 * An ISR (interrupt service routine) is a function the CPU jumps to
 * automatically when the timer matches; it must be short and it never gets
 * called by our own code. Variables shared with the main loop are therefore
 * global (and some are volatile).
 */


void TIMER0_IRQHandler(void)
{
  long  val;
  uint32_t cnt;

		if (DataRun) {                            /* Data Stream is running */
			val = DataBuf[DataOut];                 /* Get Audio Sample */
			cnt = (DataIn - DataOut) & (B_S - 1);   /* Buffer Data Count: samples waiting */
			/* CLOCK DRIFT CONTROL: the PC clock and our timer are never exactly
			 * the same speed. If the buffer is nearly FULL (the PC is a bit
			 * faster) we skip one sample to catch up; if it is nearly EMPTY
			 * (the PC is slower) we repeat the current sample (see below). */
			if (cnt == (B_S - P_C*P_S)) {           /* Too much Data in Buffer */
				DataOut++;                            /* Skip one Sample */
			}
			if (cnt > (P_C*P_S)) {                  /* Still enough Data in Buffer */
				DataOut++;                            /* Update Data Out Index */
			}                                       /* (else: not enough -> hold position) */
			DataOut &= B_S - 1;                     /* Adjust Buffer Out Index (wrap at 1024) */
			if (val < 0) VUM -= val;                /* Accumulate Neg Value */
			else         VUM += val;                /* Accumulate Pos Value (VU meter = sum of |sample|) */
			val  *= Volume;                         /* Apply Volume Level */
			val >>= 16;                             /* Adjust Value (Volume has a 16-bit scale) */
			val  += 0x8000;                         /* Add Bias: DAC wants unsigned, audio is signed */
			val  &= 0xFFFF;                         /* Mask Value */
		} else {
			val = 0x8000;                           /* DAC Middle Point = silence */
		}

		if (Mute) {
			val = 0x8000;                           /* DAC Middle Point */
		}

		/* The DAC is 10 bits: its VALUE field is bits 15:6 of the DAC register.
		 * So we keep the top 10 bits of our 16-bit sample (& 0xFFC0). */
		LPC_DAC->CR = val & 0xFFC0;             /* Set Speaker Output */

		if ((Tick++ & 0x03FF) == 0) {             /* On every 1024th Tick (~31 times a second) */
			get_potval();                           /* Get Potenciometer Value */
			if (VolCur == 0x8000) {                 /* Check for Minimum Level (PC volume at minimum) */
				Volume = 0;                           /* No Sound */
			} else {
				Volume = VolCur * PotVal;             /* Chained Volume Level: PC volume x knob */
			}
			val = VUM >> 20;                        /* Scale Accumulated Value */
			VUM = 0;                                /* Clear VUM */
			if (val > 7) val = 7;                   /* Limit Value */
			VuLevel = val;                          /* Publish for LED VU meter */
		}

		LPC_TIM0->IR = 1;                         /* Clear Interrupt Flag (otherwise it fires forever) */
}



/*****************************************************************************
**   Main Function  main()
******************************************************************************/
/* stream_music(): called by main.c when the user enters the MP3 page.
 * It (1) resets all audio state, (2) configures the analog pins, ADC and DAC,
 * (3) sets up Timer0 to interrupt at 32 kHz, and (4) starts USB so the PC can
 * find the "speaker". After it returns, everything runs in interrupts. */
void stream_music (){
  volatile uint32_t pclkdiv, pclk;

  /* Start from the same state every time the player is opened */
  DataRun = 0;
  DataIn  = 0;
  DataOut = 0;
  Tick    = 0;
  VUM     = 0;
  VuLevel = 0;
  Mute    = 0;
  VolCur  = 0x0100;                   /* default PC volume until it sets one */
  /* SystemClockUpdate() updates the SystemFrequency variable */
  SystemClockUpdate();

  /* Pin function select: each pin has 2 config bits choosing its job. */
  LPC_PINCON->PINSEL1 &=~((0x03<<18)|(0x03<<20));
  /* P0.25, A0.0, function 01, P0.26 AOUT, function 10 */
  /* P0.25 becomes ADC input (the knob), P0.26 becomes the DAC output (speaker) */
  LPC_PINCON->PINSEL1 |= ((0x01<<18)|(0x02<<20));

  /* Enable CLOCK into ADC controller */
  LPC_SC->PCONP |= (1 << 12);

  LPC_ADC->CR = 0x00200E04;		/* ADC: 10-bit AIN2 @ 4MHz */
  /* (Bit 2 = select channel AD0.2, bits 15:8 = clock divider, bit 21 = ADC
   *  powered on.) */
  LPC_DAC->CR = 0x00008000;		/* DAC Output set to Middle Point */

  /* By default, the PCLKSELx value is zero, thus, the PCLK for
  all the peripherals is 1/4 of the SystemFrequency. */
  /* Bit 2~3 is for TIMER0 */
  /* Work out the clock that actually drives Timer0 (called PCLK): the CPU clock
   * divided by a setting stored in PCLKSEL0. With the default it is CPU/4, i.e.
   * 100 MHz / 4 = 25 MHz. */
  pclkdiv = (LPC_SC->PCLKSEL0 >> 2) & 0x03;
  switch ( pclkdiv )
  {
	case 0x00:
	default:
	  pclk = SystemFrequency/4;
	break;
	case 0x01:
	  pclk = SystemFrequency;
	break;
	case 0x02:
	  pclk = SystemFrequency/2;
	break;
	case 0x03:
	  pclk = SystemFrequency/8;
	break;
  }

  /* TIMER0 SETUP. The timer counts up at PCLK; when its counter equals MR0 it
   * raises an interrupt and restarts. We want 32,000 interrupts per second, so
   * MR0 = PCLK / 32000 - 1  (about 780 counts of the 25 MHz clock). */
  LPC_SC->PCONP |= (1 << 1);          /* make sure TIMER0 is powered */
  LPC_TIM0->TCR = 2;                  /* hold counter in reset while set up */
  LPC_TIM0->PR  = 0;                  /* no prescaler */
  LPC_TIM0->MR0 = pclk/DATA_FREQ - 1; /* 32 kHz match */
  LPC_TIM0->MCR = 3;                  /* interrupt and reset on MR0 */
  LPC_TIM0->IR  = 1;                  /* clear any old match flag */
  NVIC_ClearPendingIRQ(TIMER0_IRQn);
  LPC_TIM0->TCR = 1;                  /* run */
  NVIC_EnableIRQ(TIMER0_IRQn);        /* let the CPU take the timer interrupt */

  /* Start USB: USB_Init() sets up the controller, the endpoints and the
   * interrupt; USB_Connect(TRUE) switches on the pull-up resistor ("soft
   * connect") so the PC detects a new device and starts enumeration. */
  USB_Init();				/* USB Initialization */
  USB_Connect(TRUE);		/* USB Connect */
}

/*
 * Stop streaming and fully detach from the PC's USB bus.
 * Call from the main loop when the user leaves the MP3 player.
 * (The project spec requires the player to DISCONNECT USB on exit.)
 */
void stop_music (void) {
  /* Order matters: silence the USB interrupt BEFORE sending the disconnect
   * command, because USB_Connect() uses the same SIE command registers the
   * USB interrupt handler uses. Sending it while the handler can fire can
   * leave both waiting on each other. */
  NVIC_DisableIRQ(USB_IRQn);
  USB_Connect(FALSE);                 /* SoftConnect off: PC sees unplug */
  LPC_USB->DevIntEn = 0;              /* nothing may fire until the next */
  LPC_USB->DMAIntEn = 0;              /* USB_Init() sets them up again   */
  NVIC_ClearPendingIRQ(USB_IRQn);
  USB_Configuration = 0;              /* no longer enumerated */
  NVIC_DisableIRQ(TIMER0_IRQn);       /* stop the audio interrupt */
  LPC_TIM0->TCR = 2;                  /* reset and stop the timer */
  LPC_TIM0->IR  = 1;                  /* clear any pending match */
  NVIC_ClearPendingIRQ(TIMER0_IRQn);

  DataRun = 0;                        /* clear stream state for next entry */
  DataIn  = 0;
  DataOut = 0;
  VuLevel = 0;
  LPC_DAC->CR = 0x00008000;           /* DAC to mid-point: no click */
}

/******************************************************************************
**                            End Of File
******************************************************************************/
