#pragma once
#include <cstdint>
#include <cstring>

namespace Poly1305
{
	static void ComputeTag(const uint8_t key[32], const uint8_t* data, size_t dataLen, uint8_t tag[16])
	{
		uint32_t r0 = ((uint32_t)key[0] | (uint32_t)key[1] << 8 | (uint32_t)key[2] << 16 | (uint32_t)key[3] << 24) & 0x0FFFFFFF;
		uint32_t r1 = ((uint32_t)key[3] >> 2 | (uint32_t)key[4]  << 6 | (uint32_t)key[5] << 14 | (uint32_t)key[6] << 22) & 0x0FFFFFFC;
		uint32_t r2 = ((uint32_t)key[6] >> 4 | (uint32_t)key[7] << 4 | (uint32_t)key[8] << 12 | (uint32_t)key[9] << 20) & 0x0FFFFFFC;
		uint32_t r3 = ((uint32_t)key[9]  >> 6 | (uint32_t)key[10] << 2 | (uint32_t)key[11] << 10 | (uint32_t)key[12] << 18) & 0x0FFFFFFC;
		uint32_t r4 = ((uint32_t)key[13] | (uint32_t)key[14] << 8 | (uint32_t)key[15] << 16) & 0x00FFFFFFU;

		uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;

		uint32_t h0 = 0, h1 = 0, h2 = 0, h3 = 0, h4 = 0;

		size_t off = 0;
		while (off < dataLen)
		{
			size_t blockLen = dataLen - off;
			if (blockLen > 16) blockLen = 16;

			uint8_t block[17] = {};
			memcpy(block, data + off, blockLen);
			block[blockLen] = 1;

			h0 += ((uint32_t)block[0] | (uint32_t)block[1] << 8 | (uint32_t)block[2] << 16 | (uint32_t)block[3] << 24) & 0x3FFFFFF;
			h1 += ((uint32_t)block[3] >> 2 | (uint32_t)block[4] << 6 | (uint32_t)block[5] << 14 | (uint32_t)block[6] << 22) & 0x3FFFFFF;
			h2 += ((uint32_t)block[6] >> 4 | (uint32_t)block[7] << 4 | (uint32_t)block[8] << 12 | (uint32_t)block[9] << 20) & 0x3FFFFFF;
			h3 += ((uint32_t)block[9] >> 6 | (uint32_t)block[10] << 2 | (uint32_t)block[11] << 10 | (uint32_t)block[12] << 18) & 0x3FFFFFF;
			h4 += ((uint32_t)block[13] | (uint32_t)block[14] << 8 | (uint32_t)block[15] << 16 | (uint32_t)block[16] << 24) & 0x3FFFFFF;

			uint64_t d0 = (uint64_t)h0*r0 + (uint64_t)h1*s4 + (uint64_t)h2*s3 + (uint64_t)h3*s2 + (uint64_t)h4*s1;
			uint64_t d1 = (uint64_t)h0*r1 + (uint64_t)h1*r0 + (uint64_t)h2*s4 + (uint64_t)h3*s3 + (uint64_t)h4*s2;
			uint64_t d2 = (uint64_t)h0*r2 + (uint64_t)h1*r1 + (uint64_t)h2*r0 + (uint64_t)h3*s4 + (uint64_t)h4*s3;
			uint64_t d3 = (uint64_t)h0*r3 + (uint64_t)h1*r2 + (uint64_t)h2*r1 + (uint64_t)h3*r0 + (uint64_t)h4*s4;
			uint64_t d4 = (uint64_t)h0*r4 + (uint64_t)h1*r3 + (uint64_t)h2*r2 + (uint64_t)h3*r1 + (uint64_t)h4*r0;

			uint32_t c;
			c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3FFFFFF; d1 += c;
			c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3FFFFFF; d2 += c;
			c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3FFFFFF; d3 += c;
			c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3FFFFFF; d4 += c;
			c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3FFFFFF; h0 += c * 5;
			c = h0 >> 26; h0 &= 0x3FFFFFF; h1 += c;

			off += blockLen;
		}

		uint32_t c;
		c = h1 >> 26; h1 &= 0x3FFFFFF; h2 += c;
		c = h2 >> 26; h2 &= 0x3FFFFFF; h3 += c;
		c = h3 >> 26; h3 &= 0x3FFFFFF; h4 += c;
		c = h4 >> 26; h4 &= 0x3FFFFFF; h0 += c * 5;
		c = h0 >> 26; h0 &= 0x3FFFFFF; h1 += c;

		uint32_t g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3FFFFFF;
		uint32_t g1 = h1 + c; c = g1 >> 26; g1 &= 0x3FFFFFF;
		uint32_t g2 = h2 + c; c = g2 >> 26; g2 &= 0x3FFFFFF;
		uint32_t g3 = h3 + c; c = g3 >> 26; g3 &= 0x3FFFFFF;
		uint32_t g4 = h4 + c - (1 << 26);

		uint32_t mask = (g4 >> 31) - 1;
		g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
		mask = ~mask;
		h0 = (h0 & mask) | g0;
		h1 = (h1 & mask) | g1;
		h2 = (h2 & mask) | g2;
		h3 = (h3 & mask) | g3;
		h4 = (h4 & mask) | g4;

		uint64_t f0, f1, f2, f3;
		f0 = h0 | ((uint64_t)h1 << 26);
		f1 = (h1 >> 6) | ((uint64_t)h2 << 20);
		f2 = (h2 >> 12) | ((uint64_t)h3 << 14);
		f3 = (h3 >> 18) | ((uint64_t)h4 << 8);

		uint32_t s0k = (uint32_t)key[16] | (uint32_t)key[17] << 8 | (uint32_t)key[18] << 16 | (uint32_t)key[19] << 24;
		uint32_t s1k = (uint32_t)key[20] | (uint32_t)key[21] << 8 | (uint32_t)key[22] << 16 | (uint32_t)key[23] << 24;
		uint32_t s2k = (uint32_t)key[24] | (uint32_t)key[25] << 8 | (uint32_t)key[26] << 16 | (uint32_t)key[27] << 24;
		uint32_t s3k = (uint32_t)key[28] | (uint32_t)key[29] << 8 | (uint32_t)key[30] << 16 | (uint32_t)key[31] << 24;

		f0 += s0k; uint32_t carry = (uint32_t)(f0 >> 32);
		f1 += s1k + carry; carry = (uint32_t)(f1 >> 32);
		f2 += s2k + carry; carry = (uint32_t)(f2 >> 32);
		f3 += s3k + carry;

		uint32_t out0 = (uint32_t)f0, out1 = (uint32_t)f1, out2 = (uint32_t)f2, out3 = (uint32_t)f3;
		tag[0] = (uint8_t)out0; tag[1] = (uint8_t)(out0 >> 8); tag[2] = (uint8_t)(out0 >> 16); tag[3] = (uint8_t)(out0 >> 24);
		tag[4] = (uint8_t)out1; tag[5] = (uint8_t)(out1 >> 8); tag[6] = (uint8_t)(out1 >> 16); tag[7] = (uint8_t)(out1 >> 24);
		tag[8] = (uint8_t)out2; tag[9] = (uint8_t)(out2 >> 8); tag[10] = (uint8_t)(out2 >> 16); tag[11] = (uint8_t)(out2 >> 24);
		tag[12] = (uint8_t)out3; tag[13] = (uint8_t)(out3 >> 8); tag[14] = (uint8_t)(out3 >> 16); tag[15] = (uint8_t)(out3 >> 24);
	}
}
