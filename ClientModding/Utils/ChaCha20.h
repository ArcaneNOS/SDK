#pragma once
#include <cstdint>
#include <cstring>

namespace ChaCha20
{
	inline uint32_t ROTL32(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

	inline void QuarterRound(uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d)
	{
		a += b; d ^= a; d = ROTL32(d, 16);
		c += d; b ^= c; b = ROTL32(b, 12);
		a += b; d ^= a; d = ROTL32(d, 8);
		c += d; b ^= c; b = ROTL32(b, 7);
	}

	inline void Block(const uint32_t state[16], uint32_t out[16])
	{
		memcpy(out, state, 64);
		for (int i = 0; i < 10; i++)
		{
			QuarterRound(out[0], out[4], out[8],  out[12]);
			QuarterRound(out[1], out[5], out[9],  out[13]);
			QuarterRound(out[2], out[6], out[10], out[14]);
			QuarterRound(out[3], out[7], out[11], out[15]);
			QuarterRound(out[0], out[5], out[10], out[15]);
			QuarterRound(out[1], out[6], out[11], out[12]);
			QuarterRound(out[2], out[7], out[8],  out[13]);
			QuarterRound(out[3], out[4], out[9],  out[14]);
		}
		for (int i = 0; i < 16; i++)
			out[i] += state[i];
	}

	inline void Transform(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t* data, size_t len)
	{
		uint32_t state[16];
		state[0] = 0x61707865;
		state[1] = 0x3320646e;
		state[2] = 0x79622d32;
		state[3] = 0x6b206574;

		memcpy(&state[4], key, 32);
		state[12] = counter;
		memcpy(&state[13], nonce, 12);

		uint32_t block[16];
		size_t offset = 0;

		while (offset < len)
		{
			Block(state, block);
			size_t blockLen = (len - offset < 64) ? (len - offset) : 64;
			uint8_t* keystream = reinterpret_cast<uint8_t*>(block);
			for (size_t i = 0; i < blockLen; i++)
				data[offset + i] ^= keystream[i];
			offset += 64;
			state[12]++;
		}
	}
}
