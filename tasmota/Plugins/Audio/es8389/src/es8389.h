/*
 * BinPlugin port of the ES8389 audio codec (ADC + DAC) for the I2SAUDIO plugin (CODEC 6).
 *
 * The register sequence follows Espressif's esp_codec_dev driver (device/es8389/es8389.c,
 * Apache-2.0, Copyright 2025 Espressif Systems (Shanghai) CO LTD): open() + set_fs() +
 * enable(). It is written out as plain sequential register writes (no tables) so the
 * plugin keeps no PROGMEM data and no initialised arrays.
 *
 * Fixed configuration: I2S slave, clock from the MCLK pin (MCLK = 256 * fs, rate
 * independent, like the ES8311 plugin), 16 bit, I2S format, no internal DAC reference.
 */

#ifndef _P_ES8389_H
#define _P_ES8389_H

// 7 bit I2C address: the codec's CE pin selects 0x10 (CE low) or 0x11 (CE high).
#define ES8389_ADDR_A       0x10
#define ES8389_ADDR_B       0x11

#define ES8389_CHIP_ID1_REG 0xFD     // reads 0x83
#define ES8389_CHIP_ID2_REG 0xFE     // reads 0x89

/*
 * @brief Find the ES8389, initialise it as I2S slave and start the ADC and the DAC path.
 * @param amode    AUDIO_HAL_MODE_SLAVE (master mode is not supported by this port)
 * @param bits     AUDIO_HAL_BIT_LENGTH_16BITS (other widths fall back to 16 bit)
 * @param twi_bus  out: the I2C bus (0/1) the codec answered on
 * @return ESP_OK, or -1 if no ES8389 answers on either bus
 */
MODULE_PART int32_t pes8389_codec_init(uint8_t amode, uint8_t bits, uint8_t *twi_bus);

/* Set DAC output volume, 0..100 (%). 75 % is 0 dB, like the ES8311 plugin. */
MODULE_PART esp_err_t pes8389_codec_set_voice_volume(uint8_t volume);

/* Mute(1) / unmute(0) the DAC serial port. */
MODULE_PART esp_err_t pes8389_codec_set_voice_mute(bool enable);

/* Microphone PGA gain step 0..12: 0 / 3.5 / 6.5 / 9.5 dB, then 12.5 ... 36.5 dB in 3 dB steps. */
MODULE_PART esp_err_t pes8389_codec_set_mic_gain(uint8_t step);

/* The I2C address (0x10 / 0x11) the codec answered on is kept in the plugin memory as
 * `codec_addr` (xdrv_42_i2s.cpp), valid after a successful init. */

#endif
