//
//  string_hash_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StringHash.h"

#include <cassert>
#include <type_traits>

static_assert(std::is_same<md::hash_t, std::uint64_t>::value, "Hashes use 64-bit unsigned integers");
static_assert(md::U("") == md::basis, "Empty input preserves the hash basis");
static_assert(md::U("hello") == 0xa430d84680aabd0bULL, "Narrow compile-time hash matches FNV-1a");
static_assert(md::U(L"hello") == 0xa430d84680aabd0bULL, "Wide compile-time hash matches FNV-1a");

int main() {
    assert(md::H("") == md::U(""));
    assert(md::H("hello") == md::U("hello"));
    assert(md::H("h1") == md::U("h1"));
    assert(md::H("span") == md::U("span"));
    assert(md::H(L"") == md::U(L""));
    assert(md::H(L"hello") == md::U(L"hello"));
}
