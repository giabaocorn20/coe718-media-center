/*---------------------------------------------------------------------------
* Name: KBD.c
* Purpose: MCB1700 low level Joystick
* Version: V2.0
*----------------------------------------------------------------------------
* This file is part of the uVision/ARM development tools.
* This software may only be used under the terms of a valid, current,
* end user licence from KEIL for a compatible version of KEIL software
* development tools. Nothing else gives you the right to use this software.
*
* This software is supplied "AS IS" without warranties of any kind.
*
* Copyright (c) 2008 Keil - An ARM Company. All rights reserved.
*----------------------------------------------------------------------------
* History:
* V2.0 - updated by Anita Tino for LPC1768
*----------------------------------------------------------------------------*/

#include <LPC17xx.H> /* LPC17xx definitions */
#include "KBD.h"

/* JOYSTICK DRIVER
 * The joystick is five switches wired to port 1 (GPIO1) of the LPC1768:
 *     centre = P1.20   up = P1.23   right = P1.24   down = P1.25   left = P1.26
 * The switches pull the pin LOW when pressed ("active low"), so a pin that
 * reads 0 means PRESSED. FIOPIN is the register that holds the current level of
 * every pin of the port, one bit per pin. */
		uint32_t KBD_val = 0; 
/*----------------------------------------------------------------------------
 initialize Joystick
*----------------------------------------------------------------------------*/
void KBD_Init (void) {
		/* Registers are special memory locations: writing a bit configures hardware.
		 * |= sets bits, &= ~ clears bits, so only the bits we name are touched. */
		LPC_SC->PCONP |= (1 << 15); /* enable power to GPIO & IOCON */

		/* P1.20, P1.23..26 is GPIO (Joystick) */
		LPC_PINCON->PINSEL3 &= ~((3<< 8)|(3<<14)|(3<<16)|(3<<18)|(3<<20)); 

		/* P1.20, P1.23..26 is input */
		LPC_GPIO1->FIODIR &= ~((1<<20)|(1<<23)|(1<<24)|(1<<25)|(1<<26)); 
}
/*----------------------------------------------------------------------------
 Get Joystick value.. part of get_button
*----------------------------------------------------------------------------*/
uint32_t KBD_get (void) {
		uint32_t kbd_val;
		/* Read all 32 pin levels of port 1, shift right 20 so P1.20 becomes bit 0
		 * (centre), P1.23 -> bit 3 (up), P1.24 -> bit 4 (right), P1.25 -> bit 5
		 * (down), P1.26 -> bit 6 (left); then KBD_MASK (0x79) keeps only those
		 * five bits and ignores the other pins. */
		kbd_val = (LPC_GPIO1->FIOPIN >> 20) & KBD_MASK;
		return (kbd_val);
}
		


/*----------------------------------------------------------------------------
 Get Joystick value
*----------------------------------------------------------------------------*/
uint32_t get_button (void) {
		uint32_t val = 0;
		val = KBD_get(); /* read Joystick state */
		/* Invert the bits: a pressed (low) pin becomes 1. So the result is 0 when
		 * nothing is pressed, 1 = centre, 8 = up, 16 = right, 32 = down, 64 = left.
		 * The programs compare against exactly these numbers (UP 8, DOWN 32 ...). */
		val = (~val & KBD_MASK); /* key pressed is read as a non '0' value*/
		return (val);
}
