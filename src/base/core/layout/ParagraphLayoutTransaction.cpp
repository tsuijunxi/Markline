//
//  ParagraphLayoutTransaction.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphLayoutTransaction.h"

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>

namespace md {
namespace {

std::string itemFingerprint(const InlineItem& item) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::hexfloat;
    out << static_cast<int>(item.type) << ':' << std::quoted(item.text) << ':'
        << item.sourceRange.start << ':' << item.sourceRange.end << ':'
        << item.width << ':' << item.height << ':' << item.depth << ':'
        << std::quoted(item.stableNodeId) << ':' << std::quoted(item.interactionOwnerId) << ':' << static_cast<int>(item.role) << ':'
        << std::quoted(item.url) << ':' << std::quoted(item.taskMark) << ':'
        << item.style.bold << item.style.italic << item.style.strikethrough
        << item.style.underline << item.style.code
        << static_cast<int>(item.style.scriptPosition);
    out << "|text-source-map=" << item.textSourceRanges.size();
    for (const auto& range : item.textSourceRanges) out << ':' << range.start << ',' << range.end;
    for (const auto& entry : item.metadata) out << ':' << std::quoted(entry.first) << '=' << std::quoted(entry.second);
    const std::string serialized = out.str();
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char byte : serialized) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::ostringstream fingerprint;
    fingerprint << std::hex << hash;
    return fingerprint.str();
}

}

SourceRange ParagraphLayoutTransactionRequest::sourceRange() const {
    SourceRange merged;
    for (const auto& item : items) {
        if (!item.sourceRange.isValid()) continue;
        if (!merged.isValid()) merged = item.sourceRange;
        else {
            merged.start = std::min(merged.start, item.sourceRange.start);
            merged.end = std::max(merged.end, item.sourceRange.end);
        }
    }
    return merged;
}

std::string ParagraphLayoutTransactionRequest::cacheIdentity() const {
    const uint64_t resolvedFontGeneration = fontGeneration == 0 ? generation : fontGeneration;
    std::ostringstream identity;
    identity.imbue(std::locale::classic());
    identity << std::quoted(transactionId) << "|font=" << std::quoted(fontFamily) << ':' << fontStyle << ':' << fontSize
             << "|font-generation=" << resolvedFontGeneration << "|provider=" << std::quoted(providerReceiptDigest)
             << std::hexfloat << "|width=" << maxWidth << "|line-height=" << lineHeight << "|align=" << static_cast<int>(align)
             << "|wrap=" << wrapLines << "|tab-width=" << tabWidth;
    for (const auto& item : items) identity << '|' << itemFingerprint(item);
    return identity.str();
}

}
