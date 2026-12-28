// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#ifndef _mcu_spi_magic_
#define _mcu_spi_magic_

/** 
 * Pin usage as follow:
 *                   CS  DC/RS  RESET  SDI/MOSI  SCK   LED    VCC     GND    
 * ESP32             15  12     26       13     14     32     3.3V    GND
 */

#define LED   32            
#define RS    12       
#define RESET 26
#define CS    15
#define SID   13
#define SCK   14
#define SPI_BUS_FREQUENCY 8000000

#define TFT_WIDTH 240
#define TFT_HEIGHT 320

#define CD_DATA     (digitalWrite(RS,HIGH)) 
#define CS_ACTIVE   (digitalWrite(CS,LOW)) 
#define CS_IDLE     (digitalWrite(CS, HIGH)) 

#endif // _mcu_spi_magic_
