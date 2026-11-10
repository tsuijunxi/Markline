//
//  HtmlTagNodeAlias.h
//  Markline
//
//  Created by tsuijunxi on 11/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HtmlTagNodeAlias_h
#define HtmlTagNodeAlias_h

#include "SyntaxNode.h"

namespace md { class BoldSyntaxNode; }
namespace md { class ItalicSyntaxNode; }
namespace md { class ULineSyntaxNode; }
namespace md { class UlSyntaxNode; }
namespace md { class LiSyntaxNode; }
namespace md { class TableSyntaxNode; }
namespace md { class TheadSyntaxNode; }
namespace md { class TbodySyntaxNode; }
namespace md { class TrSyntaxNode; }
namespace md { class ThSyntaxNode; }
namespace md { class TdSyntaxNode; }
namespace md { class DelSyntaxNode; }
namespace md { class HxxSyntaxNode; }
namespace md { class BrSyntaxNode; }
namespace md { class HrSyntaxNode; }

namespace md {
typedef SyntaxNode HtmlTagBaseNode;
typedef BoldSyntaxNode HtmlTagBoldNode;
typedef ItalicSyntaxNode HtmlTagItalicNode;
typedef ULineSyntaxNode HtmlTagULineNode;
typedef UlSyntaxNode HtmlTagUlNode;
typedef LiSyntaxNode HtmlTagLiNode;
typedef TableSyntaxNode HtmlTagTableNode;
typedef TheadSyntaxNode HtmlTagTheadNode;
typedef TbodySyntaxNode HtmlTagTbodyNode;
typedef TrSyntaxNode HtmlTagTrNode;
typedef ThSyntaxNode HtmlTagThNode;
typedef TdSyntaxNode HtmlTagTdNode;
typedef DelSyntaxNode HtmlTagDelNode;
typedef HxxSyntaxNode HtmlTagHxxNode;
typedef BrSyntaxNode HtmlTagBrNode;
typedef HrSyntaxNode HtmlTagHrNode;

typedef MLBuildParam HtmlBuildParam;


}
#endif /* HtmlTagNodeAlias_h */
