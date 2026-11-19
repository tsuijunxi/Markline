//
//  MarkdownExtensionRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>
#include <vector>

namespace md {

enum class MarkdownExtensionId {
    Table,
    Strikethrough,
    TaskList,
    PermissiveUrlAutolink,
    PermissiveEmailAutolink,
    PermissiveWwwAutolink,
    NoHtmlBlocks,
    NoHtmlSpans,
    NoIndentedCodeBlocks,
    LatexMathSpans,
    WikiLinks,
    Underline
};

enum class MarkdownExtensionPreset {
    CommonMark,
    GitHub,
    GitHubSafe
};

enum class MarkdownExtensionGroup {
    Core,
    GitHubFlavored,
    HtmlPolicy,
    CustomSyntax
};

struct MarkdownExtensionDescriptor {
    MarkdownExtensionId id = MarkdownExtensionId::Table;
    MarkdownExtensionGroup group = MarkdownExtensionGroup::Core;
    bool md4cBacked = true;
    bool platformPassthrough = false;
    const char* description = "";
};

struct MarkdownExtensionDiagnostic {
    MarkdownExtensionId id = MarkdownExtensionId::Table;
    std::string message;
    bool warning = false;
};

struct MarkdownExtensionState {
    MarkdownExtensionId id = MarkdownExtensionId::Table;
    bool enabled = false;
};

struct MarkdownExtensionRegistry {
    std::vector<MarkdownExtensionState> states;

    bool isEnabled(MarkdownExtensionId id) const;
    void setEnabled(MarkdownExtensionId id, bool enabled);
};

struct ResolvedMarkdownExtensions {
    MarkdownExtensionPreset preset = MarkdownExtensionPreset::CommonMark;
    MarkdownExtensionRegistry registry;
    std::vector<MarkdownExtensionDiagnostic> diagnostics;
    std::vector<std::string> allowedCustomHtmlTags;
    unsigned platformFeatureMask = 0;
    bool htmlBlocksAllowed = true;
    bool htmlSpansAllowed = true;

    bool isFeatureGateEnabled(MarkdownExtensionId id) const;
    bool isCustomHtmlTagAllowed(const std::string& tagName) const;
};

struct MarkdownExtensionOptions {
    // GitHub presets enable math delimiters; CommonMark leaves them disabled. Overrides take precedence.
    MarkdownExtensionPreset preset = MarkdownExtensionPreset::GitHubSafe;
    std::vector<MarkdownExtensionState> overrides;
    std::vector<std::string> allowedCustomHtmlTags;
    unsigned platformFeatureMask = 0;
};

class MarkdownExtensionCatalog final {
public:
    static const char* idName(MarkdownExtensionId id);
    static const char* groupName(MarkdownExtensionGroup group);
    static std::vector<MarkdownExtensionDescriptor> descriptors();
    static MarkdownExtensionRegistry registryForPreset(MarkdownExtensionPreset preset);
    static unsigned md4cFlags(const MarkdownExtensionRegistry& registry);
    static ResolvedMarkdownExtensions resolve(const MarkdownExtensionOptions& options = MarkdownExtensionOptions());
};

}
