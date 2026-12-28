// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#ifndef _DISPLAY_SPI_H_
#define _DISPLAY_SPI_H_

#include "Arduino.h"
#include <SPI.h>
#include "mcu_spi_magic.h"

/** 
 * This program implements the SPI display for the wheel.
 * if you don't need to control the LED pin,you can set it to 3.3V and set the pin definition to -1.
 * other pins can be defined by youself,for example
 * pin usage as follow:
 *                   CS  DC/RS  RESET  SDI/MOSI  SCK   LED    VCC     GND    
 * ESP32             15   12     26       13     14    32     3.3V    GND
 */

/**
 * @brief Implements the communication with the SPI controller
 */
class DISPLAY_SPI
{
	public:
		/**
		 * @brief Generates a new instance of the DISPLAY_SPI class. 
		 * @details initializes the SPI and LCD pins including CS, RS, RESET 
		 */
		DISPLAY_SPI();

		/**
		 * @brief Pass 8-bit (each) R,G,B, get back 16-bit packed color
		 * @param r - Red color value
		 * @param g - Green color value
		 * @param b - Blue color value
		 * @returns 16-bit packed color value
		 */
		uint16_t RGB_to_565(uint8_t r, uint8_t g, uint8_t b);

		/**
		 * @brief draw backgound image on the display
		 * @param image - array to image containing 565 color values per pixel
		 * @param size - the number of elements in the image (should be wxhx3)
		 */
		void draw_background(const unsigned char* image, size_t size);

		/**
		 * @brief draw image on the display
		 * @param image - array to image containing 565 color values per pixel
		 * @param size - the number of elements in the image (should be wxhx3)
		 * @param x - starting x coordinate
		 * @param y - starting y coordinate
		 * @param w - image width
		 * @param h - image height
		 */
		void draw_image(const unsigned char* image, size_t size, uint16_t x, uint16_t y, uint16_t w, uint16_t h);

		/**
		 * @brief Draws a pixel of a certain color at a certain location
		 * @param x - x coordinate of the pixel
		 * @param y - y coordinate of the pixel
		 * @param color - the color of the pixel to set
		 */
		void draw_pixel(int16_t x, int16_t y, uint16_t color);

		/**
		 * @brief Draws a horizontal line on the screen
		 * @param x - x coordinate of the start
		 * @param y - y coordinate of the start
		 * @param w - the width of the line
		 * @param color - the color to set
		 */
		void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color);
		
		/**
		 * @brief Draws a vertical line on the screen
		 * @param x - x coordinate of the start
		 * @param y - y coordinate of the start
		 * @param w - the height of the line
		 * @param color - the color to set
		 */
		void drawFastVLine(int16_t x, int16_t y, int16_t w, uint16_t color); 

		/**
		 * @brief Draws a vertical line on the screen
		 * @param x - x coordinate of the start
		 * @param y - y coordinate of the start
		 * @param x1 - x coordinate of the end
		 * @param y1 - y coordinate of the end
		 * @param color - the color to set
		 */
		void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color); 

		/**
		 * @brief Fill area from x to x+w, y to y+h
		 * @param x - x Coordinate
		 * @param y - y Coordinate
		 * @param w - width
		 * @param h - height
		 * @param color - color
		 */
		void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);

		/**
		 * @brief Fills the screen with a color
		 * @param color - the color to fill the screen with
		 */
		void fillScreen(uint16_t color); 

		/**
		 * @brief Gets teh display height
		 * @returns The display height
		 */
		int16_t get_height(void) const;

		/**
		 * @brief Gets the current display rotation
		 * @returns the rotation: 
		 * 		0  :  0 degree 
		 *		1  :  90 degree
		*		2  :  180 degree
		*		3  :  270 degree
		*/	
		uint8_t get_rotation(void) const;

		/**
		 * @brief Gets the display width
		 * @returns The display width
		 */
		int16_t get_width(void) const;

		/**
		 * @brief Initializes the display
		 */
		void init();

		/**
		* @brief Reset the display
		*/
		void reset();

		/**
		 * @brief Set display rotation
		 * @param rotation - The Rotation to set. 
		 * 					 0 - 0 degree
		 * 					 1 - 90 degree
		 * 					 2 - 180 degree
		 * 					 3 - 270 degree
		 */
		void set_rotation(uint8_t r); 

		/**
		 * @brief Toggles the backlight on or off if an LED Pin is connected
		 * @param state - true to turn the backlight on, false to turn it off. 
		 */
		void toggle_backlight(boolean state);

	protected:
		/**
		 * @brief Sets the LCD address window 
		 * @param x1 - Upper left x
		 * @param y1 - Upper left y
		 * @param x2 - Lower right x
		 * @param y2 - Lower right y
		 */
		void set_addr_window(unsigned int x1, unsigned int y1, unsigned int x2, unsigned int y2) ;

		/**
		 * @brief   Send Command handles complete sending of commands and data
		 * @param   commandByte       The Command Byte
		 * @param   dataBytes         A pointer to the Data bytes to send
		 * @param   numDataBytes      The number of bytes we should send
		 */
		void sendCommand(uint8_t commandByte, const uint8_t *dataBytes = NULL, uint8_t numDataBytes = 0);

		inline void SPI_BEGIN_TRANSACTION(void) { spi->beginTransaction(spi_settings); };
		inline void SPI_END_TRANSACTION(void) { spi->endTransaction(); };
		inline void SPI_CS_LOW(void) { digitalWrite(CS, LOW); };
		inline void SPI_CS_HIGH(void) { digitalWrite(CS, HIGH); };
		inline void SPI_DC_LOW(void) { digitalWrite(RS, LOW); };
		inline void SPI_DC_HIGH(void) { digitalWrite(RS, HIGH); };
		inline void SPI_WRITE(uint8_t b) {spi->write(b); };
		inline void SPI_WRITE16(uint16_t u) {spi->write16(u); };
		inline void START_WRITE(void) { SPI_BEGIN_TRANSACTION(); SPI_CS_LOW(); };
		inline void END_WRITE(void) { SPI_CS_HIGH(); SPI_END_TRANSACTION(); };

		void writeCommand(uint8_t cmd);

    	uint16_t rotation;
		unsigned int width = TFT_WIDTH;
		unsigned int height = TFT_HEIGHT;
		SPIClass *spi = NULL;
		SPISettings spi_settings;
};

#endif
