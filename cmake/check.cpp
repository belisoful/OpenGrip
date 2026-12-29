// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Runs every effect of a product through the null host's rules. opengrip_add_product compiles it with the effects.
#include <opengrip/nullhost/NullHost.hpp>

#include <iostream>

int main()
{
	int failures = 0;
	for (const opengrip::detail::EffectMaker& make : opengrip::detail::effectMakers()) {
		opengrip::nullhost::NullHost host(make());
		host.check();
		const std::vector<std::string> problems = host.problems();
		for (const std::string& problem : problems) {
			std::cerr << problem << '\n';
		}
		failures += problems.empty() ? 0 : 1;
	}
	std::cout << opengrip::detail::effectMakers().size() << " effects checked, " << failures << " break a rule\n";
	return failures == 0 ? 0 : 1;
}
