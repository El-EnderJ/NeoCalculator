// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only: evaluates each line of stdin as Calculation would and prints
//   line <TAB> status <TAB> exact text <TAB> decimal text <TAB> diagnostic
// The tree is built by seq_text.h, so irem(a,b), gcd(a,b), n! … are the same
// nodes the Toolbox inserts.
#include <iostream>
#include "math/CalculationEngine.h"
#include "seq_text.h"

int main(int argc, char** argv) {
    extern bool setting_complex_enabled;
    if (argc > 1 && std::string(argv[1]) == "complex") setting_complex_enabled = true;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::cout << line << '\t' << std::flush;      // before: a crash names its line
        const auto tree = seqtext::read(line);
        const numos::CalculationEvaluation r = numos::CalculationEngine::instance().evaluate(tree.get());
        std::cout << static_cast<int>(r.status) << '\t' << r.exactText << '\t' << r.approximateText << '\t' << r.diagnostic << std::endl;
    }
}
