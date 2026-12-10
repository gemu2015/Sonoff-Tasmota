/* l3bitstrea.c */



void p_shine_HuffmanCode(bitstream_t *bs, int32_t table_select, int32_t x, int32_t y);
// PIC-CROSS-ARCH FIX: parameter `h` was struct-by-value — passing a struct
// across function calls causes GCC to emit a `memcpy()` to copy it onto the
// callee's stack, and the absolute address of memcpy gets baked into the
// plugin's literal pool. PIC loader can't relocate that absolute address,
// so on a different chip it crashes (InstrFetchProhibited, junk PC).
// Switched to const pointer — no struct copy, no compiler-emitted memcpy.
void p_shine_huffman_coder_count1(bitstream_t *bs, const struct p_huffcodetab *h, int32_t v, int32_t w, int32_t x, int32_t y);

void p_encodeSideInfo( shine_global_config *config );
void p_encodeMainData( shine_global_config *config );
void p_Huffmancodebits( shine_global_config *config, int32_t *ix, gr_info *gi);

/*
  shine_format_bitstream()

  This is called after a frame of audio has been quantized and coded.
  It will write the encoded audio to the bitstream. Note that
  from a layer3 encoder's perspective the bit stream is primarily
  a series of main_data() blocks, with header and side information
  inserted at the proper locations to maintain framing. (See Figure A.7
  in the IS).
*/

MODULE_PART void p_shine_format_bitstream(shine_global_config *config) {
SETMEMREGS
  int32_t gr, ch, i;

  for ( ch =  0; ch < config->wave.channels; ch++ ) {
    for ( gr = 0; gr < config->mpeg.granules_per_frame; gr++ ) {
        int32_t *pi = &config->l3_enc[ch][gr][0];
        int32_t *pr = &config->mdct_freq[ch][gr][0];
        for ( i = 0; i < (int32_t)INTC(8); i++ ) {
          if ( (pr[i] < 0) && (pi[i] > 0) ) {
            pi[i] *= -1;
          }
        }
      }
  }
  p_encodeSideInfo( config );
  p_encodeMainData( config );
}

MODULE_PART void p_encodeMainData(shine_global_config *config) {
SETMEMREGS
  int32_t gr, ch, sfb;
  shine_side_info_t  *si = &config->side_info;

  for ( gr = 0; gr < config->mpeg.granules_per_frame; gr++ ) {
      for ( ch = 0; ch < config->wave.channels; ch++ ) {
          gr_info *gi = &(si->gr[gr].ch[ch].tt);
          unsigned slen1 = GTAB_I32(shine_slen1_tab)[ gi->scalefac_compress ];
          unsigned slen2 = GTAB_I32(shine_slen2_tab)[ gi->scalefac_compress ];
          int32_t *ix = &config->l3_enc[ch][gr][0];

          if ( gr == 0 || si->scfsi[ch][0] == 0 )
            for ( sfb = 0; sfb < 6; sfb++ )
              p_shine_putbits( &config->bs, config->scalefactor.l[gr][ch][sfb], slen1 );
          if ( gr == 0 || si->scfsi[ch][1] == 0 )
            for ( sfb = 6; sfb < 11; sfb++ )
              p_shine_putbits( &config->bs, config->scalefactor.l[gr][ch][sfb], slen1 );
          if ( gr == 0 || si->scfsi[ch][2] == 0 )
            for ( sfb = 11; sfb < 16; sfb++ )
              p_shine_putbits( &config->bs, config->scalefactor.l[gr][ch][sfb], slen2 );
          if ( gr == 0 || si->scfsi[ch][3] == 0 )
            for ( sfb = 16; sfb < 21; sfb++ )
              p_shine_putbits( &config->bs, config->scalefactor.l[gr][ch][sfb], slen2 );

          p_Huffmancodebits( config, ix, gi );
      }
  }
}

MODULE_PART void p_encodeSideInfo( shine_global_config *config ) {
SETMEMREGS
  int32_t gr, ch, scfsi_band, region;
  shine_side_info_t  *si = &config->side_info;

  p_shine_putbits( &config->bs, 0x7ff,                             11 );
  p_shine_putbits( &config->bs, config->mpeg.version,              2 );
  p_shine_putbits( &config->bs, config->mpeg.layer,                2 );
  p_shine_putbits( &config->bs, !config->mpeg.crc,                 1 );
  p_shine_putbits( &config->bs, config->mpeg.bitrate_index,        4 );
  p_shine_putbits( &config->bs, config->mpeg.samplerate_index % 3, 2 );
  p_shine_putbits( &config->bs, config->mpeg.padding,              1 );
  p_shine_putbits( &config->bs, config->mpeg.ext,                  1 );
  p_shine_putbits( &config->bs, config->mpeg.mode,                 2 );
  p_shine_putbits( &config->bs, config->mpeg.mode_ext,             2 );
  p_shine_putbits( &config->bs, config->mpeg.copyright,            1 );
  p_shine_putbits( &config->bs, config->mpeg.original,             1 );
  p_shine_putbits( &config->bs, config->mpeg.emph,                 2 );

  if ( config->mpeg.version == MPEG_I ) {
    p_shine_putbits( &config->bs, 0, 9 );
    if ( config->wave.channels == 2 )
      p_shine_putbits( &config->bs, si->private_bits, 3 );
    else
      p_shine_putbits( &config->bs, si->private_bits, 5 );
  } else {
    p_shine_putbits( &config->bs, 0, 8 );
    if ( config->wave.channels == 2 )
      p_shine_putbits( &config->bs, si->private_bits, 2 );
    else
      p_shine_putbits( &config->bs, si->private_bits, 1 );
  }

  if ( config->mpeg.version == MPEG_I )
    for ( ch = 0; ch < config->wave.channels; ch++ ) {
      for ( scfsi_band = 0; scfsi_band < 4; scfsi_band++ )
          p_shine_putbits( &config->bs, si->scfsi[ch][scfsi_band], 1 );
    }

  for ( gr = 0; gr < config->mpeg.granules_per_frame; gr++ )
    for ( ch = 0; ch < config->wave.channels ; ch++ )
      {
        gr_info *gi = &(si->gr[gr].ch[ch].tt);

        p_shine_putbits( &config->bs, gi->part2_3_length,        12 );
        p_shine_putbits( &config->bs, gi->big_values,            9 );
        p_shine_putbits( &config->bs, gi->global_gain,           8 );
        if ( config->mpeg.version == MPEG_I )
          p_shine_putbits( &config->bs, gi->scalefac_compress,   4 );
        else
          p_shine_putbits( &config->bs, gi->scalefac_compress,   9 );
        p_shine_putbits( &config->bs, 0, 1 );

        for ( region = 0; region < 3; region++ )
          p_shine_putbits( &config->bs, gi->table_select[region], 5 );

        p_shine_putbits( &config->bs, gi->region0_count, 4 );
        p_shine_putbits( &config->bs, gi->region1_count, 3 );

        if ( config->mpeg.version == MPEG_I )
          p_shine_putbits( &config->bs, gi->preflag,            1 );
        p_shine_putbits( &config->bs, gi->scalefac_scale,     1 );
        p_shine_putbits( &config->bs, gi->count1table_select, 1 );
      }
}

/* Note the discussion of huffmancodebits() on pages 28 and 29 of the IS, as
  well as the definitions of the side information on pages 26 and 27. */
MODULE_PART  void p_Huffmancodebits( shine_global_config *config, int32_t *ix, gr_info *gi ) {
SETMEMREGS
  const int32_t *scalefac = &GTAB_I32((const int32_t*)shine_scale_fact_band_index)[config->mpeg.samplerate_index * 23];
  unsigned scalefac_index;
  int32_t region1Start, region2Start;
  int32_t i, bigvalues, count1End;
  int32_t v, w, x, y;
  // Use a const pointer into the huffman table instead of a struct copy —
  // see PIC-CROSS-ARCH FIX comment on p_shine_huffman_coder_count1's decl.
  const struct p_huffcodetab *hp;
  int32_t bits;

  bits = p_shine_get_bits_count(&config->bs);

  /* 1: Write the bigvalues */
  bigvalues = gi->big_values << 1;

  scalefac_index = gi->region0_count + 1;
  region1Start = scalefac[ scalefac_index ];
  scalefac_index += gi->region1_count + 1;
  region2Start = scalefac[ scalefac_index ];

  for ( i = 0; i < bigvalues; i += 2 ) {
      /* get table pointer */
      int32_t idx = (i >= region1Start) + (i >= region2Start);
      unsigned tableindex = gi->table_select[idx];
      /* get huffman code */
      if ( tableindex ) {
          x = ix[i];
          y = ix[i + 1];
          p_shine_HuffmanCode( &config->bs, tableindex, x, y );
      }
  }

  /* 2: Write count1 area */
  hp = &GHUFF(gi->count1table_select + 32);
  count1End = bigvalues + (gi->count1 <<2);
  for ( i = bigvalues; i < count1End; i += 4 ) {
      v = ix[i];
      w = ix[i+1];
      x = ix[i+2];
      y = ix[i+3];
      p_shine_huffman_coder_count1( &config->bs, hp, v, w, x, y );
  }

  bits = p_shine_get_bits_count(&config->bs) - bits;
  bits = gi->part2_3_length - gi->part2_length - bits;
  if (bits) {
      int32_t stuffingWords = bits / 32;
      int32_t remainingBits = bits % 32;

      /* Due to the nature of the Huffman code tables, we will pad with ones */
      while ( stuffingWords-- )
        p_shine_putbits( &config->bs, ~0, 32 );
      if ( remainingBits )
        p_shine_putbits( &config->bs, (1UL << remainingBits) - 1, remainingBits );
  }
}

/* Must live in the module section: as a plain static inline the RISC-V build emits a CALL to it that leaves the plugin (blib_audit CALL-OUT) and crashes in I2SRec. */
MODULE_PART int32_t p_shine_abs_and_sign( int32_t *x ) {
  if ( *x > 0 ) return 0;
  *x *= -1;
  return 1;
}

MODULE_PART void p_shine_huffman_coder_count1( bitstream_t *bs, const struct p_huffcodetab *h, int32_t v, int32_t w, int32_t x, int32_t y ) {
SETMEMREGS
  uint32_t signv, signw, signx, signy;
  uint32_t code = 0;
  int32_t p, cbits = 0;

  signv = p_shine_abs_and_sign( &v );
  signw = p_shine_abs_and_sign( &w );
  signx = p_shine_abs_and_sign( &x );
  signy = p_shine_abs_and_sign( &y );

  p = v + (w << 1) + (x << 2) + (y << 3);
  p_shine_putbits( bs, GHUFF_TABLE(*h, p), GHUFF_HLEN(*h, p) );

  if ( v ) {
    code = signv;
    cbits = 1;
  }
  if ( w ) {
    code = (code << 1) | signw;
    cbits++;
  }
  if ( x ) {
    code = (code << 1) | signx;
    cbits++;
  }
  if ( y ) {
    code = (code << 1) | signy;
    cbits++;
  }
  p_shine_putbits( bs, code, cbits );
}

/* Implements the pseudocode of page 98 of the IS */
MODULE_PART void p_shine_HuffmanCode(bitstream_t *bs, int32_t table_select, int32_t x, int32_t y) {
SETMEMREGS
  int32_t cbits = 0, xbits = 0;
  uint32_t code = 0, ext = 0;
  unsigned signx, signy, ylen, idx;
  // PIC-CROSS-ARCH FIX: was `struct p_huffcodetab h; h = GHUFF(...)` — the
  // struct-by-value copy emits a memcpy() with absolute (firmware) address
  // baked into the literal pool. Use a const pointer instead.
  const struct p_huffcodetab *hp;

  signx = p_shine_abs_and_sign( &x );
  signy = p_shine_abs_and_sign( &y );

  hp = &GHUFF(table_select);
  ylen = hp->ylen;

  if ( table_select > 15 ) {
     /* ESC-table is used */
      unsigned linbitsx = 0, linbitsy = 0, linbits = hp->linbits;

      if ( x > 14 ) {
          linbitsx = x - 15;
          x = 15;
      }
      if ( y > 14 ) {
          linbitsy = y - 15;
          y = 15;
      }

      idx = (x * ylen) + y;
      code  = GHUFF_TABLE(*hp, idx);
      cbits = GHUFF_HLEN(*hp, idx);
      if ( x > 14 ) {
          ext   |= linbitsx;
          xbits += linbits;
      }
      if ( x != 0 ) {
          ext <<= 1;
          ext |= signx;
          xbits += 1;
      }
      if ( y > 14 ) {
          ext <<= linbits;
          ext |= linbitsy;
          xbits += linbits;
      }
      if ( y != 0 ) {
          ext <<= 1;
          ext |= signy;
          xbits += 1;
      }

      p_shine_putbits( bs, code, cbits);
      p_shine_putbits( bs, ext, xbits);
    } else {
    /* No ESC-words */
      idx = (x * ylen) + y;
      code = GHUFF_TABLE(*hp, idx);
      cbits = GHUFF_HLEN(*hp, idx);
      if ( x != 0 ) {
          code <<= 1;
          code |= signx;
          cbits += 1;
      }
      if ( y != 0 ) {
          code <<= 1;
          code |= signy;
          cbits += 1;
      }
      p_shine_putbits( bs, code, cbits);
    }
}
