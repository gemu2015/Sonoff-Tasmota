/*
  jpeg_utils.c - Version header file for Tasmota

  Copyright (C) 2021  Theo Arends

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/


#ifdef ESP32
#ifdef JPEG_PICTS

#if defined(CONFIG_IDF_TARGET_ESP32P4)
// RISC-V P4 has no software esp_jpeg / img_converters / ROM tjpgd — only the on-chip
// JPEG codec (esp_driver_jpeg). Pull in the hardware decoder; jpg_hw_decode_rgb565()
// below is the shared decode entry the xdrv_13 / xdrv_124 JPEG paths call on P4.
#include "driver/jpeg_decode.h"
#else
#include "img_converters.h"
#include "jpeg_decoder.h"
#endif

#define USE_NEW_JPG

#if defined(CONFIG_IDF_TARGET_ESP32P4)
// Hardware JPEG decode (esp_driver_jpeg) -> tightly packed RGB565.
// The software esp_jpeg_decode / tjpgd paths don't exist on the RISC-V P4, so the
// on-chip JPEG codec is the only decoder. Returns a special_malloc'd w*h*2 buffer
// (caller frees with free()), or nullptr on any failure. The decoder engine handle
// is created once and cached across calls.
uint16_t *jpg_hw_decode_rgb565(const uint8_t *jpg, uint32_t jpglen, uint16_t *width, uint16_t *height) {
  static jpeg_decoder_handle_t s_dec = nullptr;
  if (!s_dec) {
    jpeg_decode_engine_cfg_t eng = { .intr_priority = 0, .timeout_ms = 250 };
    if (jpeg_new_decoder_engine(&eng, &s_dec) != ESP_OK) { s_dec = nullptr; return nullptr; }
  }
  jpeg_decode_picture_info_t info;
  esp_err_t gie = jpeg_decoder_get_info(jpg, jpglen, &info);
  if (gie != ESP_OK) { AddLog(LOG_LEVEL_INFO, PSTR("JPGHW: get_info err=%d len=%u"), gie, (unsigned)jpglen); return nullptr; }
  uint16_t w = info.width, h = info.height;
  if (!w || !h) { AddLog(LOG_LEVEL_INFO, PSTR("JPGHW: bad size %ux%u"), w, h); return nullptr; }
  uint16_t ow = (w + 15) & ~15;            // HW output stride is padded to a 16-px multiple
  uint16_t oh = (h + 15) & ~15;
  size_t out_need = (size_t)ow * oh * 2;

  // The engine reads the bitstream and writes the output via DMA, so both buffers
  // must come from the JPEG memory allocator (DMA-capable + correctly aligned).
  jpeg_decode_memory_alloc_cfg_t in_cfg  = { .buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER };
  jpeg_decode_memory_alloc_cfg_t out_cfg = { .buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER };
  size_t in_got = 0, out_got = 0;
  uint8_t *in_buf  = (uint8_t *)jpeg_alloc_decoder_mem(jpglen, &in_cfg, &in_got);
  uint8_t *out_buf = (uint8_t *)jpeg_alloc_decoder_mem(out_need, &out_cfg, &out_got);
  if (!in_buf || !out_buf) {
    AddLog(LOG_LEVEL_INFO, PSTR("JPGHW: alloc fail in=%p(%u) out=%p(%u/need %u)"), in_buf, (unsigned)in_got, out_buf, (unsigned)out_got, (unsigned)out_need);
    if (in_buf) { free(in_buf); }
    if (out_buf) { free(out_buf); }
    return nullptr;
  }
  memcpy(in_buf, jpg, jpglen);

  jpeg_decode_cfg_t dcfg = {
    .output_format = JPEG_DECODE_OUT_FORMAT_RGB565,
    .rgb_order     = JPEG_DEC_RGB_ELEMENT_ORDER_BGR,    // matches pushColors(...,true) panel order; flip to _RGB if R/B swap
    .conv_std      = JPEG_YUV_RGB_CONV_STD_BT601,
  };
  uint32_t got = 0;
  OsWatchLoop();
  esp_err_t err = jpeg_decoder_process(s_dec, &dcfg, in_buf, jpglen, out_buf, out_got, &got);
  OsWatchLoop();
  free(in_buf);
  if (err != ESP_OK) { AddLog(LOG_LEVEL_INFO, PSTR("JPGHW: process err=%d (%ux%u in=%u out_got=%u got=%u)"), err, w, h, (unsigned)jpglen, (unsigned)out_got, (unsigned)got); free(out_buf); return nullptr; }
  AddLog(LOG_LEVEL_DEBUG, PSTR("JPGHW: OK %ux%u got=%u"), w, h, (unsigned)got);

  // Repack into a tight w*h RGB565 buffer (strip the 16-px row padding) so callers
  // get exactly the layout the software esp_jpeg_decode path produced.
  uint16_t *tight = (uint16_t *)special_malloc((size_t)w * h * 2 + 4);
  if (!tight) { free(out_buf); return nullptr; }
  if (ow == w) {
    memcpy(tight, out_buf, (size_t)w * h * 2);
  } else {
    for (uint16_t y = 0; y < h; y++) {
      memcpy(tight + (size_t)y * w, out_buf + (size_t)y * ow * 2, (size_t)w * 2);
    }
  }
  free(out_buf);
  *width = w; *height = h;
  return tight;
}
#endif // CONFIG_IDF_TARGET_ESP32P4


#ifndef USE_NEW_JPG
void rgb888_to_565(uint8_t *in, uint16_t *out, uint32_t len) {
uint8_t red, grn, blu;
uint16_t b , g, r;

  for (uint32_t cnt=0; cnt<len; cnt++) {
    blu = *in++;
    grn = *in++;
    red = *in++;

    b = (blu >> 3) & 0x1f;
    g = ((grn >> 2) & 0x3f) << 5;
    r = ((red >> 3) & 0x1f) << 11;
    *out++ = (r | g | b);
  }

}

void rgb888_to_565i(uint8_t *in, uint16_t *out, uint32_t len) {
uint8_t red, grn, blu;
uint16_t b , g, r;

  for (uint32_t cnt=0; cnt<len; cnt++) {
    blu = 255-*in++;
    grn = 255-*in++;
    red = 255-*in++;

    b = (blu >> 3) & 0x1f;
    g = ((grn >> 2) & 0x3f) << 5;
    r = ((red >> 3) & 0x1f) << 11;
    *out++ = (r | g | b);
  }
}

typedef struct {
        uint16_t width;
        uint16_t height;
        uint16_t data_offset;
        const uint8_t *input;
        uint8_t *output;
} rgb_jpg_decoder;

//input buffer
static size_t _jpg_read(void * arg, size_t index, uint8_t *buf, size_t len)
{
    rgb_jpg_decoder * jpeg = (rgb_jpg_decoder *)arg;
    if(buf) {
        memcpy(buf, jpeg->input + index, len);
    }
    return len;
}

//output buffer and image width
static bool _rgb_write(void * arg, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t *data)
{
    rgb_jpg_decoder * jpeg = (rgb_jpg_decoder *)arg;
    if(!data){
        if(x == 0 && y == 0){
            //write start
            jpeg->width = w;
            jpeg->height = h;
            //if output is null, this is BMP
            if(!jpeg->output){
                jpeg->output = (uint8_t *)malloc((w*h*3)+jpeg->data_offset);
                if(!jpeg->output){
                    return false;
                }
            }
        } else {
            //write end
        }
        return true;
    }

    size_t jw = jpeg->width*3;
    size_t t = y * jw;
    size_t b = t + (h * jw);
    size_t l = x * 3;
    uint8_t *out = jpeg->output+jpeg->data_offset;
    uint8_t *o = out;
    size_t iy, ix;

    w = w * 3;

    for(iy=t; iy<b; iy+=jw) {
        o = out+iy+l;
        for(ix=0; ix<w; ix+= 3) {
            o[ix] = data[ix+2];
            o[ix+1] = data[ix+1];
            o[ix+2] = data[ix];
        }
        data+=w;
    }
    return true;
}


esp_err_t esp_jpg_decode(size_t len, jpg_scale_t scale, jpg_reader_cb reader, jpg_writer_cb writer, void * arg);


bool jpg2rgb888(const uint8_t *src, size_t src_len, uint8_t * out, jpg_scale_t scale)
{
    rgb_jpg_decoder jpeg;
    jpeg.width = 0;
    jpeg.height = 0;
    jpeg.input = src;
    jpeg.output = out;
    jpeg.data_offset = 0;

    if(esp_jpg_decode(src_len, scale, _jpg_read, _rgb_write, (void*)&jpeg) != ESP_OK){
        return false;
    }
    return true;
}
#endif //USE_NEW_JPG
#endif // JPEG_PICTS


#if defined(JPEG_PICTS) || defined(USE_BERRY_IMAGE)
// Parses JPEG dimensions and rejects progressive JPEGs.
// *width and *height are set to 0 unless true is returned.
char get_jpeg_size(unsigned char *buffer, unsigned int data_size,
                   uint16_t *width, uint16_t *height) {
   if (!width || !height) return false;
   *width = 0;
   *height = 0;
   if (!buffer || data_size < 4 || buffer[0] != 0xFF || buffer[1] != 0xD8) {
      return false;
   }

   uint16_t w = 0;
   uint16_t h = 0;
   size_t offset = 2;
   bool found_scan = false;
   bool in_scan = false;
   while (offset < data_size) {
      if (in_scan) {
         while (offset < data_size) {
            if (buffer[offset] != 0xFF) {
               offset++;
               continue;
            }
            const size_t marker_start = offset;
            while (offset < data_size && buffer[offset] == 0xFF) offset++;
            if (offset >= data_size) return false;
            const uint8_t scan_marker = buffer[offset++];
            if (scan_marker == 0x00 || scan_marker == 0x01 ||
                (scan_marker >= 0xD0 && scan_marker <= 0xD7)) {
               continue;
            }
            if (scan_marker == 0xD9) {
               *width = w;
               *height = h;
               return true;
            }
            offset = marker_start;
            in_scan = false;
            break;
         }
         if (in_scan || offset >= data_size) return false;
      }

      if (buffer[offset] != 0xFF) return false;
      while (offset < data_size && buffer[offset] == 0xFF) offset++;
      if (offset >= data_size) return false;
      const uint8_t marker = buffer[offset++];
      if (marker == 0xD9 || marker == 0xD8 || marker == 0x00) return false;
      if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;
      if (data_size - offset < 2) return false;

      const size_t segment_length = ((size_t)buffer[offset] << 8) | buffer[offset + 1];
      if (segment_length < 2 || segment_length > data_size - offset) return false;
      if (marker == 0xC2) {
         return false;
      }
      if (marker == 0xC0) {
         if (segment_length < 8) return false;
         const uint8_t components = buffer[offset + 7];
         if (components == 0 || segment_length < 8 + (size_t)components * 3) return false;
         h = ((uint16_t)buffer[offset + 3] << 8) | buffer[offset + 4];
         w = ((uint16_t)buffer[offset + 5] << 8) | buffer[offset + 6];
         if (w == 0 || h == 0) return false;
      }

      const size_t segment_end = offset + segment_length;
      if (marker == 0xDA) {
         if (w == 0 || h == 0) return false;
         found_scan = true;
         offset = segment_end;
         in_scan = true;
      } else {
         offset = segment_end;
         in_scan = found_scan;
      }
   }
   return false;
}
#endif // JPEG_PICTS || USE_BERRY_IMAGE

#endif //ESP32

#ifdef USE_DISPLAY_DUMP
#define bytesPerPixel 3
#define fileHeaderSize 14
#define infoHeaderSize 40

void createBitmapFileHeader(uint32_t height, uint32_t width, uint8_t *fileHeader) {
  int paddingSize = (4 - (width*bytesPerPixel) % 4) % 4;

    int fileSize = fileHeaderSize + infoHeaderSize + (bytesPerPixel*width+paddingSize) * height;
    memset(fileHeader,0,fileHeaderSize);
    fileHeader[ 0] = (unsigned char)('B');
    fileHeader[ 1] = (unsigned char)('M');
    fileHeader[ 2] = (unsigned char)(fileSize    );
    fileHeader[ 3] = (unsigned char)(fileSize>> 8);
    fileHeader[ 4] = (unsigned char)(fileSize>>16);
    fileHeader[ 5] = (unsigned char)(fileSize>>24);
    fileHeader[10] = (unsigned char)(fileHeaderSize + infoHeaderSize);

}

void createBitmapInfoHeader(uint32_t height, uint32_t width, uint8_t *infoHeader ) {
    memset(infoHeader,0,infoHeaderSize);

    infoHeader[ 0] = (unsigned char)(infoHeaderSize);
    infoHeader[ 4] = (unsigned char)(width    );
    infoHeader[ 5] = (unsigned char)(width>> 8);
    infoHeader[ 6] = (unsigned char)(width>>16);
    infoHeader[ 7] = (unsigned char)(width>>24);
    infoHeader[ 8] = (unsigned char)(height    );
    infoHeader[ 9] = (unsigned char)(height>> 8);
    infoHeader[10] = (unsigned char)(height>>16);
    infoHeader[11] = (unsigned char)(height>>24);
    infoHeader[12] = (unsigned char)(1);
    infoHeader[14] = (unsigned char)(bytesPerPixel*8);
    infoHeader[24] = (unsigned char)0x13;  // 72 dpi
    infoHeader[25] = (unsigned char)0x0b;
    infoHeader[28] = (unsigned char)0x13;
    infoHeader[29] = (unsigned char)0x0b;

}
#endif // USE_DISPLAY_DUMP
