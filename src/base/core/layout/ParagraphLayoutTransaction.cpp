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
#include <cstring>
#include <limits>

namespace md {
namespace {

uint64_t doubleBits(double value) {
    static_assert(sizeof(double) == sizeof(uint64_t) && std::numeric_limits<double>::is_iec559,
                  "cache metrics require IEEE-754 binary64 doubles");
    uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// Feed fields directly into the existing 64-bit fingerprint instead of
// formatting/copying the full text and per-byte source map first. Never hash
// struct storage: padding and object addresses are not semantic input.
struct ItemFingerprint {
    uint64_t value = 1469598103934665603ull;
    void byte(unsigned char v) { value = (value ^ v) * 1099511628211ull; }
    void word(uint64_t v) {
        for (int i = 0; i < 8; ++i, v >>= 8) byte(static_cast<unsigned char>(v));
    }
    void text(const std::string& v) {
        word(v.size());
        for (unsigned char c : v) byte(c);
    }
    void number(double v) { word(doubleBits(v)); }

};

// Internal keys are length-prefixed bytes, not diagnostic text. Emit numbers
// explicitly rather than copying struct storage, padding, or native byte order.
void appendWord(std::string& key, uint64_t value) {
    for (int i = 0; i < 8; ++i, value >>= 8) key.push_back(static_cast<char>(value & 0xff));
}

void appendText(std::string& key, const std::string& value) {
    appendWord(key, value.size());
    key.append(value);
}

void appendNumber(std::string& key, double value) { appendWord(key, doubleBits(value)); }

uint64_t itemFingerprint(const InlineItem& item) {
    ItemFingerprint out;
    out.word(static_cast<uint64_t>(item.type)); out.text(item.text);
    out.word(item.sourceRange.start); out.word(item.sourceRange.end);
    out.number(item.width); out.number(item.height); out.number(item.depth);
    out.text(item.stableNodeId); out.text(item.interactionOwnerId); out.word(static_cast<uint64_t>(item.role));
    out.text(item.url); out.text(item.taskMark);
    out.byte(item.style.bold); out.byte(item.style.italic); out.byte(item.style.strikethrough);
    out.byte(item.style.underline); out.byte(item.style.code);
    out.word(static_cast<uint64_t>(item.style.scriptPosition));
    out.word(item.textSourceRanges.size());
    for (const auto& range : item.textSourceRanges) { out.word(range.start); out.word(range.end); }
    out.word(item.metadata.size());
    for (const auto& entry : item.metadata) { out.text(entry.first); out.text(entry.second); }
    return out.value;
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
    return cacheIdentityInNamespace({});
}

std::string ParagraphLayoutTransactionRequest::cacheIdentityInNamespace(const std::string& prefix) const {
    const uint64_t resolvedFontGeneration = fontGeneration == 0 ? generation : fontGeneration;
    std::string identity;
    identity.reserve(prefix.size() + (prefix.empty() ? 0 : 1) + transactionId.size() + fontFamily.size() + providerReceiptDigest.size() + items.size() * 8 + 96);
    if (!prefix.empty()) {
        identity.append(prefix);
        identity.push_back('|');
    }
    appendText(identity, transactionId);
    appendText(identity, fontFamily);
    appendWord(identity, fontStyle);
    appendWord(identity, fontSize);
    appendWord(identity, resolvedFontGeneration);
    appendText(identity, providerReceiptDigest);
    appendNumber(identity, maxWidth);
    appendNumber(identity, lineHeight);
    appendWord(identity, static_cast<uint64_t>(align));
    identity.push_back(wrapLines ? 1 : 0);
    appendNumber(identity, tabWidth);
    appendWord(identity, items.size());
    for (const auto& item : items) appendWord(identity, itemFingerprint(item));
    return identity;
}

}
