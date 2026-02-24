#pragma once

#include <cstddef>
#include <cstdint>

namespace detail
{
	template <size_t N>
	class XorStr
	{
		char m_data[N];
		int m_key;

	public:
		constexpr XorStr(const char (&str)[N], int key) : m_data{}, m_key(key)
		{
			for (size_t i = 0; i < N; ++i)
				m_data[i] = str[i] ^ static_cast<char>((key + i) & 0xFF);
		}

		const char* get() const
		{
			thread_local char buf[512];
			const volatile char* p = m_data;
			for (size_t i = 0; i < N; ++i)
				buf[i] = p[i] ^ static_cast<char>((m_key + i) & 0xFF);
			return buf;
		}
	};
}

#define XS(s) \
	(::detail::XorStr<sizeof(s)>(s, (__LINE__ * 37 + 0x5A) & 0xFF).get())
