//
//  StringHash.h
//  Markline
//
//  Created by tsuijunxi on 2026/03/30.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef StringHash_h
#define StringHash_h

#include <cstdint>

namespace md {


typedef std::uint64_t hash_t;
 
constexpr hash_t prime = 0x100000001B3ull;
constexpr hash_t basis = 0xCBF29CE484222325ull;
 
inline hash_t H(const char *str) {
    hash_t ret{basis};
    while(*str){
        ret ^= *str;
        ret *= prime;
        str++;
    }
    return ret;
}

inline hash_t H(const wchar_t *str) {
    hash_t ret{basis};
    while(*str){
        ret ^= *str;
        ret *= prime;
        str++;
    }
    return ret;
}

inline constexpr hash_t U(const char *str, hash_t last_value = basis) {
    return *str ? U(str+1, (*str ^ last_value) * prime) : last_value;
}


inline constexpr hash_t U(const wchar_t *str, hash_t last_value = basis) {
    return *str ? U(str+1, (*str ^ last_value) * prime) : last_value;
}

}
#endif 
