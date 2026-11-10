//
//  TextLayout.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>
#include <algorithm>
#include <memory>
#include "Rectangle2D.h"


namespace md {
	class TextLayout {

	public:
		virtual ~TextLayout() = default;
		virtual std::shared_ptr<Rectangle2D> getBounds() = 0;

		// Visual bounds can omit whitespace. Layout needs the full advance width.
		virtual double getAdvanceWidth() {
			const std::shared_ptr<Rectangle2D> bounds = getBounds();
			return bounds ? bounds->getWidth() + bounds->getX() : 0.0;
		}

		virtual double getAscent() {
			const std::shared_ptr<Rectangle2D> bounds = getBounds();
			return bounds ? std::max(0.0, -bounds->getY()) : 0.0;
		}

		virtual double getDescent() {
			const std::shared_ptr<Rectangle2D> bounds = getBounds();
			return bounds ? std::max(0.0, bounds->getY() + bounds->getHeight()) : 0.0;
		}

	};
}
