#include "FusionHostImports.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace k2040::fusion_qam;
int main() {
    static_assert(requiredHostExports.size()==117);
    unsigned calls=0;
    assert(!FirstMissingHostExport([&](const char*){++calls;return true;}));
    assert(calls==117);
    for(std::size_t i=0;i<requiredHostExports.size();++i) {
        calls=0;
        const auto* missing=FirstMissingHostExport([&](const char* n) {
            ++calls;
            return std::strcmp(n,requiredHostExports[i])!=0;
        });
        assert(missing==requiredHostExports[i] && calls==i+1);
    }
    std::puts("PASS: complete 117-export contract and all 117 individual missing-export cases.");
}
