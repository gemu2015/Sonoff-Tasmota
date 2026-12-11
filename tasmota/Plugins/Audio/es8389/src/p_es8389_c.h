/*
 * BinPlugin port of the ES8389 audio codec for the I2SAUDIO plugin (CODEC 6).
 * See es8389.h for the scope. Style follows p_es8311_c.h: every entry is a
 * MODULE_PART, all I2C goes through the I2C_* macros, the bus is auto-scanned.
 *
 * Register sequence: Espressif esp_codec_dev, device/es8389/es8389.c (Apache-2.0,
 * Copyright 2025 Espressif Systems (Shanghai) CO LTD), es8389_open() + es8389_set_fs()
 * + es8389_enable(true), reduced to the fixed configuration documented in es8389.h.
 *
 * Plugin rules kept: no tables, no initialised arrays, no constant above 12 bit,
 * no division (the volume scaling uses a multiply and a shift).
 */

#include "../../es8156/src/audio_hal.h"
#include "es8389.h"

/* ES8389 register map (subset used here), names as in Espressif's es8389_reg.h */
#define ES8389_RESET_REG00              0x00
#define ES8389_MISC_CONTROL_REG01       0x01
#define ES8389_CLK_MANAGER_REG02        0x02
#define ES8389_CLK_MANAGER_REG03        0x03
#define ES8389_CLK_MANAGER_REG04        0x04
#define ES8389_CLK_MANAGER_REG05        0x05
#define ES8389_CLK_MANAGER_REG06        0x06
#define ES8389_CLK_MANAGER_REG07        0x07
#define ES8389_CLK_MANAGER_REG08        0x08
#define ES8389_CLK_MANAGER_REG09        0x09
#define ES8389_CLK_MANAGER_REG0A        0x0A
#define ES8389_CLK_MANAGER_REG0B        0x0B
#define ES8389_CLK_MANAGER_REG0C        0x0C
#define ES8389_CLK_MANAGER_REG0D        0x0D
#define ES8389_CLK_MANAGER_REG0F        0x0F
#define ES8389_CLK_MANAGER_REG10        0x10
#define ES8389_ADC_SP_CONTROL_REG20     0x20
#define ES8389_ADC_SP_CONTROL_REG21     0x21
#define ES8389_ADC_SP_CONTROL_REG22     0x22
#define ES8389_ADC_SP_CONTROL_REG23     0x23
#define ES8389_ADC_SP_CONTROL_REG24     0x24
#define ES8389_ADC_SP_CONTROL_REG25     0x25
#define ES8389_ADC_SP_CONTROL_REG26     0x26
#define ES8389_ADC_SP_CONTROL_REG27     0x27
#define ES8389_ADC_SP_CONTROL_REG28     0x28
#define ES8389_ADC_SP_CONTROL_REG2A     0x2A
#define ES8389_ADC_SP_CONTROL_REG2F     0x2F
#define ES8389_ADC_SP_CONTROL_REG31     0x31
#define ES8389_DAC_CONTROL_REG40        0x40
#define ES8389_DAC_CONTROL_REG41        0x41
#define ES8389_DAC_CONTROL_REG42        0x42
#define ES8389_DAC_CONTROL_REG43        0x43
#define ES8389_DAC_CONTROL_REG44        0x44
#define ES8389_DAC_CONTROL_REG45        0x45
#define ES8389_DAC_CONTROL_REG46        0x46
#define ES8389_DAC_CONTROL_REG47        0x47
#define ES8389_DAC_CONTROL_REG48        0x48
#define ES8389_DAC_CONTROL_REG49        0x49
#define ES8389_DAC_CONTROL_REG4D        0x4D
#define ES8389_VMID_CONTROL_REG60       0x60
#define ES8389_ANALOG_CONTROL_REG61     0x61
#define ES8389_ANALOG_CONTROL_REG62     0x62
#define ES8389_ANALOG_CONTROL_REG63     0x63
#define ES8389_ANALOG_CONTROL_REG64     0x64
#define ES8389_ANALOG_CONTROL_REG69     0x69
#define ES8389_ANALOG_CONTROL_REG6B     0x6B
#define ES8389_ANALOG_CONTROL_REG6D     0x6D
#define ES8389_ANALOG_CONTROL_REG6E     0x6E
#define ES8389_ANALOG_CONTROL_REG6F     0x6F
#define ES8389_ANALOG_CONTROL_REG70     0x70
#define ES8389_PGA1_GAIN_CONTROL_REG72  0x72
#define ES8389_PGA1_GAIN_CONTROL_REG73  0x73
#define ES8389_CHIP_MISC_CONTROL_REGF0  0xF0
#define ES8389_CSM_STATE_REGF1          0xF1
#define ES8389_ISOLATION_CONTROL_REGF3  0xF3

/* data length / format bits (es8389_reg.h): 16 bit = 3 << 5, I2S = 0 << 2 */
#define ES8389_S16_LE                   0x60
#define ES8389_MASK_DATALEN             0xE0
#define ES8389_MASK_DAIFMT              0x1C

/* microphone input select (PGA register bits 6:4): differential MIC1P-MIC1N on the left,
 * and the right channel's differential pair, as esp_codec_dev defaults. */
#define ES8389_INSEL                    0x10

/* initial microphone PGA step (see pes8389_codec_set_mic_gain): step 12 = code 0b1110 = +36.5 dB. The on-board
 * MEMS microphones of the ESP32-S31 CB V1.1 deliver almost nothing at +24.5 dB / 0 dB (RMS 2); with
 * +36.5 dB PGA and +24 dB ADC the room is at about -45 dBFS (measured 11.12.2026) */
#ifndef ES8389_MIC_GAIN_INIT
#define ES8389_MIC_GAIN_INIT            12
#endif
/* initial ADC volume of the two mic channels: 0xBF = 0 dB, 0.5 dB per step, 0xEF = +24 dB. */
#ifndef ES8389_ADC_VOL_INIT
#define ES8389_ADC_VOL_INIT             0xEF
#endif

MODULE_PART esp_err_t pes8389_write_reg(uint8_t reg_addr, uint8_t data) {
    SETMEMREGS
    I2C_beginTransmission(codec_addr);
    I2C_write(reg_addr);
    I2C_write(data);
    I2C_endTransmission(true);
    return 0;
}

MODULE_PART uint8_t pes8389_read_reg(uint8_t reg_addr) {
    SETMEMREGS
    uint8_t data;
    I2C_beginTransmission(codec_addr);
    I2C_write(reg_addr);
    I2C_endTransmission(false);
    I2C_requestFrom(codec_addr, (size_t)1);
    data = I2C_read();
    return data;
}

// read-modify-write: only the bits in `mask` are changed
MODULE_PART void pes8389_update_bits(uint8_t reg_addr, uint8_t mask, uint8_t val) {
    SETMEMREGS
    uint8_t regv = pes8389_read_reg(reg_addr);
    regv &= ~mask;
    regv |= (val & mask);
    pes8389_write_reg(reg_addr, regv);
}

MODULE_PART int32_t pes8389_codec_init(uint8_t amode, uint8_t bits, uint8_t *twi_bus) {
    SETMEMREGS

    // --- find the codec: address 0x10 or 0x11, bus 0 or 1 ---
    uint8_t bus = 0;
    I2C_SETWIRE(bus);
    codec_addr = ES8389_ADDR_A;
    if (!I2cSetDevice(codec_addr, bus)) {
        codec_addr = ES8389_ADDR_B;
        if (!I2cSetDevice(codec_addr, bus)) {
            bus++;
            I2C_SETWIRE(bus);
            codec_addr = ES8389_ADDR_A;
            if (!I2cSetDevice(codec_addr, bus)) {
                codec_addr = ES8389_ADDR_B;
                if (!I2cSetDevice(codec_addr, bus)) {
                    return -1;
                }
            }
        }
    }

    *twi_bus = bus;
    I2cSetActiveFound(codec_addr, PSTR("ES8389"), bus);

    // chip id: 0x83 0x89 on an ES8389 (informational, the init goes on either way)
    uint8_t id1 = pes8389_read_reg(ES8389_CHIP_ID1_REG);
    uint8_t id2 = pes8389_read_reg(ES8389_CHIP_ID2_REG);
    AddLog(LOG_LEVEL_INFO, PSTR("ES8389: addr %02x bus %d chip id %02x%02x"), codec_addr, bus, id1, id2);

    // --- es8389_open(): reset, analog + clock manager, serial ports ---
    pes8389_write_reg(ES8389_ISOLATION_CONTROL_REGF3, 0x00);
    pes8389_write_reg(ES8389_RESET_REG00, 0x7E);
    pes8389_write_reg(ES8389_ISOLATION_CONTROL_REGF3, 0x38);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG24, 0x64);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG25, 0x04);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG45, 0x03);
    pes8389_write_reg(ES8389_VMID_CONTROL_REG60, 0x2A);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG61, 0xC9);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG62, 0x4F);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG63, 0x06);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG6B, 0x00);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG6D, 0x16);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG6E, 0xAA);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG6F, 0x66);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG70, 0x99);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG23, 0x00);
    pes8389_write_reg(ES8389_PGA1_GAIN_CONTROL_REG72, ES8389_INSEL);
    pes8389_write_reg(ES8389_PGA1_GAIN_CONTROL_REG73, ES8389_INSEL);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG10, 0xC4);
    pes8389_write_reg(ES8389_MISC_CONTROL_REG01, 0x08);
    pes8389_write_reg(ES8389_CSM_STATE_REGF1, 0x00);
    pes8389_write_reg(0x12, 0x01);
    pes8389_write_reg(0x13, 0x01);
    pes8389_write_reg(0x14, 0x01);
    pes8389_write_reg(0x15, 0x01);
    pes8389_write_reg(0x16, 0x35);
    pes8389_write_reg(0x17, 0x09);
    pes8389_write_reg(0x18, 0x91);
    pes8389_write_reg(0x19, 0x28);
    pes8389_write_reg(0x1A, 0x01);
    pes8389_write_reg(0x1B, 0x01);
    pes8389_write_reg(0x1C, 0x11);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG2A, 0x00);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG20, ES8389_S16_LE);   // 16 bit, I2S, ADC port enabled
    pes8389_write_reg(ES8389_DAC_CONTROL_REG40, ES8389_S16_LE);      // 16 bit, I2S, DAC port enabled
    pes8389_write_reg(ES8389_CHIP_MISC_CONTROL_REGF0, 0x01);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG02, 0x00);               // clock from the MCLK pin
    pes8389_write_reg(ES8389_CLK_MANAGER_REG04, 0x00);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG05, 0x10);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG06, 0x00);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG07, 0xC0);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG08, 0x00);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG09, 0xC0);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG0A, 0x80);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG0B, 0x04);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG0C, 0x01);               // MCLK / LRCK = 256 (high byte)
    pes8389_write_reg(ES8389_CLK_MANAGER_REG0D, 0x00);               // MCLK / LRCK = 256 (low byte)
    pes8389_write_reg(ES8389_CLK_MANAGER_REG0F, 0x10);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG21, 0x1F);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG22, 0x7F);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG2F, 0xC0);
    pes8389_write_reg(0x30, 0xF4);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG31, 0x00);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG44, 0x00);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG41, 0x7F);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG42, 0x7F);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG43, 0x10);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG49, 0x0F);
    pes8389_write_reg(0x4C, 0xC0);

    pes8389_write_reg(ES8389_RESET_REG00, 0x00);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG03, 0xC1);
    pes8389_write_reg(ES8389_RESET_REG00, 0x01);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG4D, 0x00);

    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG26, 0xBF);            // ADC volume 0 dB
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG27, ES8389_ADC_VOL_INIT);   // the two mic channels, see above
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG28, ES8389_ADC_VOL_INIT);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG46, 0xBF);               // DAC volumes 0 dB
    pes8389_write_reg(ES8389_DAC_CONTROL_REG47, 0xBF);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG48, 0xBE);

    // I2S slave (bit 0 of reg 0x01 = 0), clock source MCLK pin, MCLK / SCLK not inverted
    pes8389_update_bits(ES8389_MISC_CONTROL_REG01, 0x01, 0x00);
    pes8389_update_bits(ES8389_CLK_MANAGER_REG02, 0xC0, 0x00);
    pes8389_update_bits(ES8389_CLK_MANAGER_REG02, 0x02, 0x00);
    pes8389_update_bits(ES8389_CLK_MANAGER_REG02, 0x01, 0x00);
    // no internal DAC reference on the second ADC channel: plain microphone capture
    pes8389_write_reg(ES8389_CHIP_MISC_CONTROL_REGF0, 0x12);

    // --- es8389_set_fs(): word length and format (the clock needs no rate setup with MCLK) ---
    pes8389_update_bits(ES8389_ADC_SP_CONTROL_REG20, ES8389_MASK_DATALEN, ES8389_S16_LE);
    pes8389_update_bits(ES8389_DAC_CONTROL_REG40, ES8389_MASK_DATALEN, ES8389_S16_LE);
    pes8389_update_bits(ES8389_CLK_MANAGER_REG0C, 0xE0, 0x00);
    pes8389_update_bits(ES8389_ADC_SP_CONTROL_REG20, ES8389_MASK_DAIFMT, 0x00);
    pes8389_update_bits(ES8389_DAC_CONTROL_REG40, ES8389_MASK_DAIFMT, 0x00);

    // --- es8389_enable(true): bias on ---
    pes8389_write_reg(ES8389_DAC_CONTROL_REG4D, 0x00);
    pes8389_update_bits(ES8389_ANALOG_CONTROL_REG69, 0x20, 0x20);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG61, 0xD9);
    pes8389_write_reg(ES8389_ANALOG_CONTROL_REG64, 0x8F);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG10, 0xE4);
    pes8389_write_reg(ES8389_RESET_REG00, 0x01);
    pes8389_write_reg(ES8389_CLK_MANAGER_REG03, 0xC3);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG24, 0x6A);
    pes8389_write_reg(ES8389_ADC_SP_CONTROL_REG25, 0x0A);

    // unmute the ADC serial port (bits 1:0 of reg 0x20), set the microphone gain
    pes8389_update_bits(ES8389_ADC_SP_CONTROL_REG20, 0x03, 0x00);
    pes8389_codec_set_mic_gain(ES8389_MIC_GAIN_INIT);

    return ESP_OK;
}

MODULE_PART esp_err_t pes8389_codec_set_voice_volume(uint8_t volume) {
    SETMEMREGS
    if (volume > 100) {
        volume = 100;
    }
    // 0..100 % -> 0..255, 75 % = 0xBF = 0 dB (653 / 256 = 2.55); multiply and shift, no division
    uint8_t vol = (uint8_t)(((uint32_t)volume * 653) >> 8);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG46, vol);
    pes8389_write_reg(ES8389_DAC_CONTROL_REG47, vol);
    return ESP_OK;
}

MODULE_PART esp_err_t pes8389_codec_set_voice_mute(bool enable) {
    SETMEMREGS
    // bits 1:0 of the DAC serial port register hold the DAC in reset / mute
    pes8389_update_bits(ES8389_DAC_CONTROL_REG40, 0x03, enable ? 0x03 : 0x00);
    return ESP_OK;
}

MODULE_PART esp_err_t pes8389_codec_set_mic_gain(uint8_t step) {
    SETMEMREGS
    // PGA gain codes (es8389_reg.h): 0 0 dB, 1 3.5, 2 6.5, 3 9.5, then 6 12.5, 7 15.5 ... 14 36.5 dB
    // (codes 4 and 5 do not exist). Step 0..12 -> code 0..3, 6..14.
    uint8_t code = step;
    if (code > 12) {
        code = 12;
    }
    if (code > 3) {
        code += 2;
    }
    pes8389_write_reg(ES8389_PGA1_GAIN_CONTROL_REG72, ES8389_INSEL | code);
    pes8389_write_reg(ES8389_PGA1_GAIN_CONTROL_REG73, ES8389_INSEL | code);
    return ESP_OK;
}
