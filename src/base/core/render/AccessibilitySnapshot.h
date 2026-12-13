//
//  AccessibilitySnapshot.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTree.h"

#include <cstdint>
#include <string>
#include <vector>

namespace md {

enum class AccessibilityAction {
    Activate = 0,
    Open = 1,
    Toggle = 2,
    Copy = 3,
    Inspect = 4
};

enum class AccessibilityRole {
    Unknown = 0,
    Container = 1,
    Paragraph = 2,
    Line = 3,
    Text = 4,
    Link = 5,
    Image = 6,
    Task = 7,
    Code = 8,
    List = 9,
    Quote = 10,
    Table = 11,
    TableCell = 12,
    Rule = 13,
    CustomView = 14,
    Heading = 15
};

struct AccessibilityNode {
    int id = -1;
    int targetIdentifier = -1;
    int parentId = -1;
    // Optional document identity; frame-local nodes keep the zero/empty defaults.
    uint64_t hostId = 0;
    std::string stableId;
    AccessibilityRole role = AccessibilityRole::Unknown;
    std::string blockContainerId;
    FrameRect rect = {0, 0, 0, 0};
    SourceRange sourceRange;
    int lineIndex = -1;
    int paintOrder = 0;
    uint64_t snapshotRevision = 0;
    bool interactive = false;
    std::string url;
    std::string label;
    std::vector<std::string> imageResourceIds;
    std::vector<int> children;
    int headingLevel = 0;
    bool checked = false;

    bool hasSemanticRange() const {
        return sourceRange.isValid();
    }

    // Derived from role/interaction state; no per-node action allocation.
    bool supportsAction(AccessibilityAction action) const;
};

struct AccessibilityDocumentIdentity {
    uint64_t generation = 0;
    int nodeId = -1;
    uint64_t hostId = 0;
    std::string stableId;
};

struct AccessibilitySnapshot {
    std::vector<AccessibilityNode> nodes;
    bool usesRenderTree = false;
    uint64_t revision = 0;

    const AccessibilityNode* nodeById(int id) const;
};

AccessibilityRole accessibilityRoleForItem(const FrameRenderItem& item);
AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree);
AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree, uint64_t revision);
AccessibilitySnapshot buildAccessibilitySnapshot(const RenderTree& frameTree, uint64_t revision, const std::string& source);
void applyAccessibilityDocumentIdentities(AccessibilitySnapshot& snapshot, const std::vector<AccessibilityDocumentIdentity>& identities,
    uint64_t activeGeneration);


}
