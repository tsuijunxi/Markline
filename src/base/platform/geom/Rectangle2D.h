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
