//
//  Rectangle2D.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

namespace md {

	class Rectangle2D {

	public:
		virtual ~Rectangle2D() = default;

		virtual double getX() = 0;

		virtual double getY() = 0;

		virtual double getWidth() = 0;

		virtual double getHeight() = 0;
	};
}
