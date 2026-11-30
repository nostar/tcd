// tcd - optional mbelib-neo vocoders, one independent state per module (see NeoVocoders.h).

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

#include <cstring>
#include <iostream>
#include "NeoVocoders.h"

// DMR 72-bit frame interleave (same as DroidStar / MMDVM)
static const int rW[36] = {0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,2,0,2,0,2,0,2,0,2,0,2,0,2};
static const int rX[36] = {23,10,22,9,21,8,20,7,19,6,18,5,17,4,16,3,15,2,14,1,13,0,12,10,11,9,10,8,9,7,8,6,7,5,6,4};
static const int rY[36] = {0,2,0,2,0,2,0,2,0,3,0,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3,1,3};
static const int rZ[36] = {5,3,4,2,3,1,2,0,1,13,0,12,22,11,21,10,20,9,19,8,18,7,17,6,16,5,15,4,14,3,13,2,12,1,11,0};

static const uint8_t DMR_SILENCE[9]   = { 0xb9, 0xe8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2a, 0x6b };
static const uint8_t DSTAR_SILENCE[9] = { 0x9e, 0x8d, 0x32, 0x88, 0x26, 0x1a, 0x3f, 0x61, 0xe8 };
static const uint8_t IMBE_SILENCE[11] = { 0x04, 0x0c, 0xfd, 0x7b, 0xfb, 0x7d, 0xf2, 0x7b, 0x3d, 0x9e, 0x45 };

static void dmr_pack(char fr[4][24], uint8_t *d)
{
	memset(d, 0, 9);
	int k = 0;
	for (int i = 0; i < 9; ++i)
		for (int j = 0; j < 8; j += 2, ++k)
		{
			if (fr[rW[k]][rX[k]]) d[i] |= uint8_t(1 << (7 - j));
			if (fr[rY[k]][rZ[k]]) d[i] |= uint8_t(1 << (7 - (j + 1)));
		}
}

static void dmr_unpack(const uint8_t *d, char fr[4][24])
{
	memset(fr, 0, 96);
	int k = 0;
	for (int i = 0; i < 9; ++i)
		for (int j = 0; j < 8; j += 2, ++k)
		{
			fr[rY[k]][rZ[k]] = char(1 & (d[i] >> (7 - (j + 1))));
			fr[rW[k]][rX[k]] = char(1 & (d[i] >> (7 - j)));
		}
}

// start a fresh history when a new stream begins on this module
static bool fresh(uint16_t sid, bool &used, uint16_t &cur_sid)
{
	if (used && cur_sid == sid)
		return false;
	used = true;
	cur_sid = sid;
	return true;
}

CNeoVocoders::~CNeoVocoders()
{
	for (auto &m : mods)
	{
		mbe_ambe2450EncoderFree(m.second.ambe_enc);
		mbe_imbe4400EncoderFree(m.second.imbe_enc);
		mbe_ambe2400EncoderFree(m.second.dstar_enc);
	}
}

bool CNeoVocoders::Init(const std::string &modules)
{
	for (auto c : modules)
	{
		auto &m = mods[c];
		m.ambe_enc = mbe_ambe2450EncoderAlloc();
		m.imbe_enc = mbe_imbe4400EncoderAlloc();
		m.dstar_enc = mbe_ambe2400EncoderAlloc();
		if (nullptr == m.ambe_enc || nullptr == m.imbe_enc || nullptr == m.dstar_enc)
		{
			std::cerr << "Could not allocate the mbelib-neo encoders" << std::endl;
			return true;
		}
		for (auto s : { &m.ambe_e, &m.ambe_d, &m.imbe_e, &m.imbe_d, &m.dstar_e, &m.dstar_d })
			mbe_initMbeParms(&s->cur, &s->prev, &s->enh);
	}
	std::cout << "D-Star, AMBE+2 and IMBE vocoders: mbelib-neo " << mbe_versionString() << " (one state per module)" << std::endl;
	return false;
}

void CNeoVocoders::EncodeDMR(char module, uint16_t sid, const int16_t *pcm, uint8_t *dmr)
{
	memcpy(dmr, DMR_SILENCE, 9);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &m = it->second;
	std::lock_guard<std::mutex> lock(m.ambe_e.mux);
	if (fresh(sid, m.ambe_e.used, m.ambe_e.sid))
	{
		mbe_ambe2450EncoderReset(m.ambe_enc);
		mbe_initMbeParms(&m.ambe_e.cur, &m.ambe_e.prev, &m.ambe_e.enh);
	}
	char d[49], fr[4][24];
	if (mbe_encodeAmbe2450ParmsShort(m.ambe_enc, pcm, d, &m.ambe_e.cur, &m.ambe_e.prev) < 0)
		return;
	mbe_moveMbeParms(&m.ambe_e.cur, &m.ambe_e.prev);
	if (mbe_encodeAmbe3600x2450Frame(d, fr) >= 0)
		dmr_pack(fr, dmr);
}

void CNeoVocoders::DecodeDMR(char module, uint16_t sid, const uint8_t *dmr, int16_t *pcm)
{
	memset(pcm, 0, 320);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &s = it->second.ambe_d;
	std::lock_guard<std::mutex> lock(s.mux);
	if (fresh(sid, s.used, s.sid))
		mbe_initMbeParms(&s.cur, &s.prev, &s.enh);
	char fr[4][24], d[49];
	dmr_unpack(dmr, fr);
	if (mbe_processAmbe3600x2450Frame((short *)pcm, nullptr, fr, d, &s.cur, &s.prev, &s.enh) < 0)
		memset(pcm, 0, 320);
}

void CNeoVocoders::EncodeDStar(char module, uint16_t sid, const int16_t *pcm, uint8_t *dstar)
{
	memcpy(dstar, DSTAR_SILENCE, 9);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &m = it->second;
	std::lock_guard<std::mutex> lock(m.dstar_e.mux);
	if (fresh(sid, m.dstar_e.used, m.dstar_e.sid))
	{
		mbe_ambe2400EncoderReset(m.dstar_enc);
		mbe_initMbeParms(&m.dstar_e.cur, &m.dstar_e.prev, &m.dstar_e.enh);
	}
	char d[49], fr[4][24];
	if (mbe_encodeAmbe2400ParmsShort(m.dstar_enc, pcm, d, &m.dstar_e.cur, &m.dstar_e.prev) < 0)
		return;
	mbe_moveMbeParms(&m.dstar_e.cur, &m.dstar_e.prev);
	if (mbe_encodeAmbe3600x2400Frame(d, fr) >= 0)
		mbe_encodeDStarDVData(fr, dstar);
}

void CNeoVocoders::DecodeDStar(char module, uint16_t sid, const uint8_t *dstar, int16_t *pcm)
{
	memset(pcm, 0, 320);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &s = it->second.dstar_d;
	std::lock_guard<std::mutex> lock(s.mux);
	if (fresh(sid, s.used, s.sid))
		mbe_initMbeParms(&s.cur, &s.prev, &s.enh);
	char fr[4][24], d[49];
	if (mbe_decodeDStarDVData(dstar, fr) < 0 ||
	    mbe_processAmbe3600x2400Frame((short *)pcm, nullptr, fr, d, &s.cur, &s.prev, &s.enh) < 0)
		memset(pcm, 0, 320);
}

void CNeoVocoders::EncodeIMBE(char module, uint16_t sid, const int16_t *pcm, uint8_t *imbe)
{
	memcpy(imbe, IMBE_SILENCE, 11);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &m = it->second;
	std::lock_guard<std::mutex> lock(m.imbe_e.mux);
	if (fresh(sid, m.imbe_e.used, m.imbe_e.sid))
	{
		mbe_imbe4400EncoderReset(m.imbe_enc);
		mbe_initMbeParms(&m.imbe_e.cur, &m.imbe_e.prev, &m.imbe_e.enh);
	}
	char d[88];
	if (mbe_encodeImbe4400ParmsShort(m.imbe_enc, pcm, d, &m.imbe_e.cur, &m.imbe_e.prev) < 0)
		return;
	mbe_moveMbeParms(&m.imbe_e.cur, &m.imbe_e.prev);
	memset(imbe, 0, 11);
	for (int i = 0; i < 88; i++)
		if (d[i])
			imbe[i >> 3] |= uint8_t(0x80 >> (i & 7));
}

void CNeoVocoders::DecodeIMBE(char module, uint16_t sid, const uint8_t *imbe, int16_t *pcm)
{
	memset(pcm, 0, 320);
	auto it = mods.find(module);
	if (it == mods.end())
		return;
	auto &s = it->second.imbe_d;
	std::lock_guard<std::mutex> lock(s.mux);
	if (fresh(sid, s.used, s.sid))
		mbe_initMbeParms(&s.cur, &s.prev, &s.enh);
	char d[88];
	for (int i = 0; i < 88; i++)
		d[i] = char((imbe[i >> 3] >> (7 - (i & 7))) & 1);
	if (mbe_processImbe4400Data((short *)pcm, nullptr, d, &s.cur, &s.prev, &s.enh) < 0)
		memset(pcm, 0, 320);
}
