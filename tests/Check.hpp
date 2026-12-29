// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  Check.hpp
	@brief The checks of OpenGrip's own tests. A program returns the number of failed ones.
*/
#pragma once

#include <iostream>

namespace check {

inline int failures = 0;

inline void that(bool passed, const char* text, const char* file, int line)
{
	if (!passed) {
		++failures;
		std::cerr << file << ':' << line << ": " << text << '\n';
	}
}

inline int result(const char* name)
{
	std::cout << name << (failures == 0 ? ": passed\n" : ": FAILED\n");
	return failures == 0 ? 0 : 1;
}

}  // namespace check

#define CHECK(...) ::check::that(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)
