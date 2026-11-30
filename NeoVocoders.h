#pragma once

// tcd - optional mbelib-neo vocoders (https://github.com/arancormonk/mbelib-neo) for
// D-Star, DMR/YSF/NXDN and P25, with one independent state per module, so that
// simultaneous streams on different modules never share vocoder history.
// Built only with `neo = true` in tcd.mk.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <mbelib-neo/mbelib.h>

class CNeoVocoders
{
public:
	~CNeoVocoders();
	bool Init(const std::string &modules);
	// DMR/YSF/NXDN AMBE+2 3600x2450, 9 bytes with FEC (DMR air layout)
	void EncodeDMR(char module, uint16_t sid, const int16_t *pcm, uint8_t *dmr);
	void DecodeDMR(char module, uint16_t sid, const uint8_t *dmr, int16_t *pcm);
	// D-Star AMBE 3600x2400, 9 bytes as on air
	void EncodeDStar(char module, uint16_t sid, const int16_t *pcm, uint8_t *dstar);
	void DecodeDStar(char module, uint16_t sid, const uint8_t *dstar, int16_t *pcm);
	// P25 IMBE 4400, 11 bytes u0..u7 MSB first (same layout as imbe_vocoder encode_4400)
	void EncodeIMBE(char module, uint16_t sid, const int16_t *pcm, uint8_t *imbe);
	void DecodeIMBE(char module, uint16_t sid, const uint8_t *imbe, int16_t *pcm);

private:
	struct SState
	{
		std::mutex mux;
		mbe_parms cur, prev, enh;
		uint16_t sid = 0;
		bool used = false;
	};
	struct SModule
	{
		mbe_ambe2450_encoder *ambe_enc = nullptr;
		mbe_imbe4400_encoder *imbe_enc = nullptr;
		mbe_ambe2400_encoder *dstar_enc = nullptr;
		SState ambe_e, ambe_d, imbe_e, imbe_d, dstar_e, dstar_d;
	};
	std::unordered_map<char, SModule> mods;
};
