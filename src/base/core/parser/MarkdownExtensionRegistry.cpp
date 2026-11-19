//
//  MarkdownExtensionRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownExtensionRegistry.h"
#include "md4c.h"

#include <algorithm>
#include <sstream>

namespace md {

const char* MarkdownExtensionCatalog::idName(MarkdownExtensionId id) {
    switch (id) {
        case MarkdownExtensionId::Table: return "table";
        case MarkdownExtensionId::Strikethrough: return "strikethrough";
        case MarkdownExtensionId::TaskList: return "task-list";
        case MarkdownExtensionId::PermissiveUrlAutolink: return "permissive-url-autolink";
        case MarkdownExtensionId::PermissiveEmailAutolink: return "permissive-email-autolink";
        case MarkdownExtensionId::PermissiveWwwAutolink: return "permissive-www-autolink";
        case MarkdownExtensionId::NoHtmlBlocks: return "no-html-blocks";
        case MarkdownExtensionId::NoHtmlSpans: return "no-html-spans";
        case MarkdownExtensionId::NoIndentedCodeBlocks: return "no-indented-code-blocks";
        case MarkdownExtensionId::LatexMathSpans: return "latex-math-spans";
        case MarkdownExtensionId::WikiLinks: return "wiki-links";
        case MarkdownExtensionId::Underline: return "underline";
    }
    return "table";
}

const char* MarkdownExtensionCatalog::groupName(MarkdownExtensionGroup group) {
    switch (group) {
        case MarkdownExtensionGroup::Core: return "core";
        case MarkdownExtensionGroup::GitHubFlavored: return "gfm";
        case MarkdownExtensionGroup::HtmlPolicy: return "html-policy";
        case MarkdownExtensionGroup::CustomSyntax: return "custom-syntax";
    }
    return "core";
}

std::vector<MarkdownExtensionDescriptor> MarkdownExtensionCatalog::descriptors() {
    return {{MarkdownExtensionId::Table, MarkdownExtensionGroup::GitHubFlavored, true, true, "GFM table block parsing"},
        {MarkdownExtensionId::Strikethrough, MarkdownExtensionGroup::GitHubFlavored, true, true, "GFM strikethrough span parsing"},
        {MarkdownExtensionId::TaskList, MarkdownExtensionGroup::GitHubFlavored, true, true, "GFM task-list item markers"},
        {MarkdownExtensionId::PermissiveUrlAutolink, MarkdownExtensionGroup::GitHubFlavored, true, false, "bare URL autolink parsing"},
        {MarkdownExtensionId::PermissiveEmailAutolink, MarkdownExtensionGroup::GitHubFlavored, true, false, "bare email autolink parsing"},
        {MarkdownExtensionId::PermissiveWwwAutolink, MarkdownExtensionGroup::GitHubFlavored, true, false, "bare www autolink parsing"},
        {MarkdownExtensionId::NoHtmlBlocks, MarkdownExtensionGroup::HtmlPolicy, true, false, "disable raw HTML block parsing"},
        {MarkdownExtensionId::NoHtmlSpans, MarkdownExtensionGroup::HtmlPolicy, true, false, "disable raw HTML span parsing"},
        {MarkdownExtensionId::NoIndentedCodeBlocks, MarkdownExtensionGroup::Core, true, false, "disable indented code blocks"},
        {MarkdownExtensionId::LatexMathSpans, MarkdownExtensionGroup::CustomSyntax, true, true, "LaTeX inline and display math"},
        {MarkdownExtensionId::WikiLinks, MarkdownExtensionGroup::CustomSyntax, true, true, "wiki-style links"},
        {MarkdownExtensionId::Underline, MarkdownExtensionGroup::CustomSyntax, true, true, "underline spans"}};
}

bool MarkdownExtensionRegistry::isEnabled(MarkdownExtensionId id) const {
    for (const auto& state : states) {
        if (state.id == id) return state.enabled;
    }
    return false;
}

void MarkdownExtensionRegistry::setEnabled(MarkdownExtensionId id, bool enabled) {
    for (auto& state : states) {
        if (state.id == id) {
            state.enabled = enabled;
            return;
        }
    }
    states.push_back({id, enabled});
}

MarkdownExtensionRegistry MarkdownExtensionCatalog::registryForPreset(MarkdownExtensionPreset preset) {
    MarkdownExtensionRegistry registry;
    switch (preset) {
        case MarkdownExtensionPreset::CommonMark:
            break;
        case MarkdownExtensionPreset::GitHub:
            registry.setEnabled(MarkdownExtensionId::Table, true);
            registry.setEnabled(MarkdownExtensionId::Strikethrough, true);
            registry.setEnabled(MarkdownExtensionId::TaskList, true);
            registry.setEnabled(MarkdownExtensionId::LatexMathSpans, true);
            registry.setEnabled(MarkdownExtensionId::PermissiveUrlAutolink, true);
            registry.setEnabled(MarkdownExtensionId::PermissiveEmailAutolink, true);
            registry.setEnabled(MarkdownExtensionId::PermissiveWwwAutolink, true);
            break;
        case MarkdownExtensionPreset::GitHubSafe:
            registry = registryForPreset(MarkdownExtensionPreset::GitHub);
            registry.setEnabled(MarkdownExtensionId::NoHtmlBlocks, true);
            break;
    }
    return registry;
}

unsigned MarkdownExtensionCatalog::md4cFlags(const MarkdownExtensionRegistry& registry) {
    unsigned flags = 0;
    if (registry.isEnabled(MarkdownExtensionId::Table)) flags |= MD_FLAG_TABLES;
    if (registry.isEnabled(MarkdownExtensionId::Strikethrough)) flags |= MD_FLAG_STRIKETHROUGH;
    if (registry.isEnabled(MarkdownExtensionId::TaskList)) flags |= MD_FLAG_TASKLISTS;
    if (registry.isEnabled(MarkdownExtensionId::PermissiveUrlAutolink)) flags |= MD_FLAG_PERMISSIVEURLAUTOLINKS;
    if (registry.isEnabled(MarkdownExtensionId::PermissiveEmailAutolink)) flags |= MD_FLAG_PERMISSIVEEMAILAUTOLINKS;
    if (registry.isEnabled(MarkdownExtensionId::PermissiveWwwAutolink)) flags |= MD_FLAG_PERMISSIVEWWWAUTOLINKS;
    if (registry.isEnabled(MarkdownExtensionId::NoHtmlBlocks)) flags |= MD_FLAG_NOHTMLBLOCKS;
    if (registry.isEnabled(MarkdownExtensionId::NoHtmlSpans)) flags |= MD_FLAG_NOHTMLSPANS;
    if (registry.isEnabled(MarkdownExtensionId::NoIndentedCodeBlocks)) flags |= MD_FLAG_NOINDENTEDCODEBLOCKS;
    if (registry.isEnabled(MarkdownExtensionId::LatexMathSpans)) flags |= MD_FLAG_LATEXMATHSPANS;
    if (registry.isEnabled(MarkdownExtensionId::WikiLinks)) flags |= MD_FLAG_WIKILINKS;
    if (registry.isEnabled(MarkdownExtensionId::Underline)) flags |= MD_FLAG_UNDERLINE;
    return flags;
}

bool ResolvedMarkdownExtensions::isFeatureGateEnabled(MarkdownExtensionId id) const {
    return registry.isEnabled(id);
}

bool ResolvedMarkdownExtensions::isCustomHtmlTagAllowed(const std::string& tagName) const {
    if (!htmlSpansAllowed && !htmlBlocksAllowed) return false;
    return std::find(allowedCustomHtmlTags.begin(), allowedCustomHtmlTags.end(), tagName) != allowedCustomHtmlTags.end();
}

ResolvedMarkdownExtensions MarkdownExtensionCatalog::resolve(const MarkdownExtensionOptions& options) {
    ResolvedMarkdownExtensions resolved;
    resolved.preset = options.preset;
    resolved.registry = registryForPreset(options.preset);
    resolved.allowedCustomHtmlTags = options.allowedCustomHtmlTags;
    resolved.platformFeatureMask = options.platformFeatureMask;

    for (const auto& overrideState : options.overrides) {
        resolved.registry.setEnabled(overrideState.id, overrideState.enabled);
    }

    resolved.htmlBlocksAllowed = !resolved.registry.isEnabled(MarkdownExtensionId::NoHtmlBlocks);
    resolved.htmlSpansAllowed = !resolved.registry.isEnabled(MarkdownExtensionId::NoHtmlSpans);

    for (const auto& descriptor : descriptors()) {
        if (!descriptor.platformPassthrough) continue;
        if (!resolved.registry.isEnabled(descriptor.id)) continue;
        resolved.diagnostics.push_back({descriptor.id, std::string(idName(descriptor.id)) + " requires platform renderer passthrough", true});
    }

    if (!resolved.htmlSpansAllowed && !resolved.allowedCustomHtmlTags.empty()) {
        resolved.diagnostics.push_back({MarkdownExtensionId::NoHtmlSpans, "custom HTML tags are configured while HTML spans are disabled", true});
    }
    if (!resolved.htmlBlocksAllowed && resolved.registry.isEnabled(MarkdownExtensionId::Table)) {
        resolved.diagnostics.push_back({MarkdownExtensionId::NoHtmlBlocks, "safe HTML policy can still be combined with GFM table parsing", false});
    }
    return resolved;
}

}
